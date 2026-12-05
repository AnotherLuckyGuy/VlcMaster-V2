package fr.popov.homerun

import org.json.JSONArray
import org.json.JSONObject
import java.net.URLEncoder

/** Un programme du guide (heures en secondes depuis 1970, UTC). */
data class Prog(val start: Long, val end: Long, val title: String, val episode: String?, val synopsis: String?) {
    fun timeRange(): String = "${hm(start)} – ${hm(end)}"
}

class GuideCh(val num: String, val name: String) {
    val progs = ArrayList<Prog>()
}

fun nowEpoch(): Long = System.currentTimeMillis() / 1000
/** Heure au format choisi (TimeFmt). */
fun hm(t: Long): String = TimeFmt.time(t)

/**
 * Guide TV — guide XMLTV de la playlist (choisi dans Paramètres, sinon annoncé par la playlist : Xmltv.kt),
 * sinon service guide de SiliconDust (api.hdhomerun.com), interrogé avec le
 * DeviceAuth publié par le tuner (http://<tuner>/discover.json).  Chaque requête
 * renvoie quelques heures de programmes ; on enchaîne (&Start=) jusqu'à ~24 h.
 */
object Guide {
    @Volatile var channels: Map<String, GuideCh> = emptyMap()
        private set
    @Volatile var loadedAt = 0L
        private set
    @Volatile var maxEnd = 0L
        private set

    class GuideException(val kind: Int, msg: String) : Exception(msg)

    /** Source du guide chargé (« X:adresse » ou « H:tuner ») : une autre source invalide l'ancien guide. */
    @Volatile var key = ""
        private set
    /** Guide XMLTV : chaînes du guide, et lien chaîne de la playlist (url) → chaîne du guide. */
    @Volatile var xml: List<Xmltv.XCh>? = null
        private set
    @Volatile private var xmlMap: Map<String, GuideCh> = emptyMap()
    /** Nombre de chaînes de la liste reliées au guide XMLTV (après [map]). */
    @Volatile var linked = 0
        private set

    /** Guide XMLTV à utiliser : celui choisi pour la playlist, sinon celui qu'elle annonce (pays du système). */
    fun xmlSrc(prefs: Prefs, playlistTvg: String): String =
        prefs.plEpg(prefs.plCur).ifEmpty { Iptv.pickTvg(playlistTvg, java.util.Locale.getDefault().country) }

    fun keyFor(xmlSrc: String, base: String) = if (xmlSrc.isNotEmpty()) "X:$xmlSrc" else "H:$base"

    /** Vide le guide si la source change (autre playlist, autre guide). */
    fun useKey(k: String) {
        if (k == key) return
        key = k
        channels = emptyMap(); xml = null; xmlMap = emptyMap(); linked = 0; loadedAt = 0; maxEnd = 0
    }

    /** Télécharge le guide de la source choisie (bloquant).  Lève GuideException en cas d'échec. */
    fun load(base: String, xmlSrc: String) {
        useKey(keyFor(xmlSrc, base))
        if (xmlSrc.isEmpty()) { load(base); return }
        val k = key
        val res = try {
            Xmltv.unpack(Xmltv.open(xmlSrc)).use { Xmltv.parse(it) }
        } catch (e: Exception) {
            throw GuideException(R.string.guide_err_service, e.message ?: e.javaClass.simpleName)
        }
        if (res.isEmpty()) throw GuideException(R.string.xmltv_err_none, "")
        if (k != key) return                                  // source changée pendant le chargement
        xml = res
        xmlMap = emptyMap()
        maxEnd = res.maxOf { it.progs.last().end }
        loadedAt = System.currentTimeMillis()
    }

    /** XMLTV : relie les chaînes de la playlist au guide (tvg-id, nom normalisé, début de nom). */
    fun map(list: List<Channel>) {
        val x = xml ?: return
        val m = Xmltv.map(list, x)
        val conv = HashMap<Xmltv.XCh, GuideCh>()
        xmlMap = m.mapValues { (_, g) -> conv.getOrPut(g) { GuideCh("", g.name).also { it.progs.addAll(g.progs) } } }
        linked = m.size
    }

    /** Télécharge le guide SiliconDust (bloquant). Lève GuideException en cas d'échec. */
    fun load(base: String) {
        val auth = try {
            JSONObject(Net.get("$base/discover.json")).optString("DeviceAuth", "")
        } catch (e: Exception) {
            throw GuideException(R.string.guide_err_no_tuner, e.message ?: "")
        }
        if (auth.isEmpty()) throw GuideException(R.string.guide_err_no_tuner, base)
        val res = LinkedHashMap<String, GuideCh>()
        val now = nowEpoch()
        var start = 0L
        var end = 0L
        var firstError: Exception? = null
        for (i in 0 until 8) {
            var url = "https://api.hdhomerun.com/api/guide.php?DeviceAuth=" + URLEncoder.encode(auth, "UTF-8")
            if (start > 0) url += "&Start=$start"
            val txt = try { Net.get(url, 15000) } catch (e: Exception) { if (res.isEmpty()) firstError = e; break }
            val arr = try {
                JSONArray(txt)
            } catch (e: Exception) {
                // réponse qui n'est pas un guide : son début, lisible à l'écran (au lieu de « JSON »)
                if (res.isEmpty()) firstError = Exception(unexpected(txt))
                break
            }
            val before = end
            end = maxOf(end, merge(res, arr))
            if (end <= before) break
            start = end
            if (end >= now + 24 * 3600) break
        }
        if (res.isEmpty()) {
            firstError?.let { throw GuideException(R.string.guide_err_service, it.message ?: "") }
            throw GuideException(R.string.guide_err_empty, "")
        }
        if (key != "H:$base") return
        channels = res
        maxEnd = end
        loadedAt = System.currentTimeMillis()
    }

    /** « réponse inattendue (123 octets) : <html>… » (↔ correctif Linux 3.12.1). */
    fun unexpected(txt: String): String {
        val n = txt.toByteArray().size
        val head = txt.trim().replace(Regex("[\r\n\t]"), " ")
        val prefix = (App.instanceOrNull()?.getString(R.string.guide_unexpected, n) ?: "réponse inattendue ($n octets) :") + " "
        val room = (160 - prefix.length).coerceAtLeast(20)
        return prefix + if (head.length > room) head.take(room) + "..." else head
    }

    /** Ajoute une page de programmes, sans doublons, triée par heure ; renvoie la fin la plus tardive. */
    private fun merge(res: MutableMap<String, GuideCh>, arr: JSONArray): Long {
        var maxE = 0L
        for (i in 0 until arr.length()) {
            val c = arr.optJSONObject(i) ?: continue
            val num = c.optString("GuideNumber", "")
            val progs = c.optJSONArray("Guide") ?: continue
            if (num.isEmpty()) continue
            val g = res.getOrPut(num) { GuideCh(num, c.optString("GuideName", "")) }
            for (j in 0 until progs.length()) {
                val p = progs.optJSONObject(j) ?: continue
                val st = p.optLong("StartTime")
                val en = p.optLong("EndTime")
                if (en <= st) continue
                if (g.progs.isNotEmpty() && st < g.progs.last().end) continue // chevauchement entre pages
                val et = p.optString("EpisodeTitle").takeIf { it.isNotEmpty() }
                val enr = p.optString("EpisodeNumber").takeIf { it.isNotEmpty() }
                val ep = if (et != null && enr != null) "$et ($enr)" else et ?: enr
                g.progs += Prog(st, en, p.optString("Title", ""), ep, p.optString("Synopsis").takeIf { it.isNotEmpty() })
                if (en > maxE) maxE = en
            }
        }
        return maxE
    }

    fun forChannel(ch: Channel): GuideCh? = if (xml != null) xmlMap[ch.url] else channels[ch.num]

    fun at(ch: Channel, t: Long = nowEpoch()): Prog? = forChannel(ch)?.progs?.firstOrNull { t >= it.start && t < it.end }

    fun next(ch: Channel, t: Long = nowEpoch()): Prog? = forChannel(ch)?.progs?.firstOrNull { it.start >= t }

    /** Guide à rafraîchir pour la source [k] (autre source, jamais chargé, trop ancien ou fin proche) ;
     *  un guide XMLTV n'est retéléchargé que toutes les 6 h au plus. */
    fun stale(k: String = key): Boolean {
        if (k != key || loadedAt == 0L) return true
        val age = System.currentTimeMillis() - loadedAt
        if (xml != null) return age > 6 * 3600_000L
        return age > 3 * 3600_000L || maxEnd < nowEpoch() + 6 * 3600
    }
}
