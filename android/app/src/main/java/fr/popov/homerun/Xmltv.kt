package fr.popov.homerun

import org.xml.sax.Attributes
import org.xml.sax.InputSource
import org.xml.sax.helpers.DefaultHandler
import java.io.BufferedInputStream
import java.io.IOException
import java.io.InputStream
import java.io.StringReader
import java.text.Normalizer
import java.util.zip.GZIPInputStream
import java.util.zip.ZipInputStream
import javax.xml.parsers.SAXParserFactory

/**
 * Guide TV au format XMLTV : adresse http(s) ou fichier choisi (content://), .xml brut, .xml.gz ou .zip.
 * Analyse en flux (SAX : pas de copie du fichier en mémoire), programmes gardés de 6 h avant à 4 jours
 * après maintenant.  Correspondance avec la playlist : tvg-id, puis nom normalisé, puis début de nom.
 *                                                         (↔ src/xmltv.h, GuideMap de src/guide_data.h)
 */
object Xmltv {
    /** Chaîne du guide : identifiant, premier nom affiché, clés de nom (4 au plus), programmes triés. */
    class XCh(val id: String) {
        var name = ""
        val keys = ArrayList<String>(2)
        val progs = ArrayList<Prog>()
    }

    class XmltvException(msg: String) : IOException(msg)

    /** Ouvre la source : http(s), content:// ou file:// / chemin. */
    fun open(src: String): InputStream {
        val s = src.trim()
        return when {
            s.startsWith("http://", true) || s.startsWith("https://", true) -> {
                val c = Net.open(s, timeout = 30000)
                val code = c.responseCode
                if (code !in 200..299) { c.disconnect(); throw IOException("HTTP $code") }
                c.inputStream
            }
            s.startsWith("content://") ->
                App.instance.contentResolver.openInputStream(android.net.Uri.parse(s)) ?: throw IOException(s)
            else -> java.io.FileInputStream(s.removePrefix("file://"))
        }
    }

    /** Flux XML d'un fichier brut, .gz ou .zip (premier .xml de l'archive, à défaut le premier fichier). */
    fun unpack(raw: InputStream): InputStream {
        val b = BufferedInputStream(raw, 65536)
        b.mark(4)
        val m0 = b.read(); val m1 = b.read()
        b.reset()
        if (m0 == 0x1f && m1 == 0x8b) return GZIPInputStream(b, 65536)
        if (m0 == 'P'.code && m1 == 'K'.code) {
            val z = ZipInputStream(b)
            // ZipInputStream ne lit qu'en avant : premier fichier .xml de l'archive
            var e = z.nextEntry
            while (e != null && (e.isDirectory || !e.name.endsWith(".xml", true))) e = z.nextEntry
            if (e == null) throw XmltvException(App.instanceOrNull()?.getString(R.string.xmltv_err_empty_zip) ?: "empty zip")
            return z
        }
        return b
    }

    /** Heure XMLTV « AAAAMMJJhhmmss +hhmm » en secondes depuis 1970 (UTC) ; 0 si illisible. */
    fun time(s: String?): Long {
        if (s == null) return 0
        val v = IntArray(6); val w = intArrayOf(4, 2, 2, 2, 2, 2)
        var i = 0
        for (k in 0 until 6) {
            if (k >= 4 && (i >= s.length || !s[i].isDigit())) break
            for (j in 0 until w[k]) {
                if (i >= s.length || !s[i].isDigit()) return 0
                v[k] = v[k] * 10 + (s[i] - '0'); i++
            }
        }
        var t = daysFromCivil(v[0], v[1], v[2]) * 86400 + v[3] * 3600L + v[4] * 60L + v[5]
        while (i < s.length && s[i] == ' ') i++
        if (i + 4 < s.length && (s[i] == '+' || s[i] == '-') && (1..4).all { s[i + it].isDigit() }) {
            val off = ((s[i + 1] - '0') * 10 + (s[i + 2] - '0')) * 3600 + ((s[i + 3] - '0') * 10 + (s[i + 4] - '0')) * 60
            t -= if (s[i] == '+') off else -off
        }
        return t
    }

    private fun daysFromCivil(y0: Int, m: Int, d: Int): Long {
        val y = if (m <= 2) y0 - 1 else y0
        val era = (if (y >= 0) y else y - 399) / 400
        val yoe = (y - era * 400).toLong()
        val doy = ((153 * (m + (if (m > 2) -3 else 9)) + 2) / 5 + d - 1).toLong()
        val doe = yoe * 365 + yoe / 4 - yoe / 100 + doy
        return era * 146097L + doe - 719468
    }

    /**
     * Clé de comparaison d'un nom de chaîne : minuscules, sans accents ni ponctuation, « + » → « plus »,
     * suffixe HD / FHD / UHD / 4K / SD retiré (« TF1 HD » = « tf1 », « Canal+ » = « canalplus »).
     */
    fun normKey(s: String): String {
        val t = Normalizer.normalize(s, Normalizer.Form.NFD)
        val o = StringBuilder()
        for (c in t) {
            if (c in '̀'..'ͯ') continue
            if (c == '+') { o.append("plus"); continue }
            if (c.isLetterOrDigit()) o.append(c.lowercaseChar())
        }
        for (suf in arrayOf("fhd", "uhd", "hd", "4k", "sd"))
            if (o.length > suf.length + 1 && o.endsWith(suf)) { o.setLength(o.length - suf.length); break }
        return o.toString()
    }

    /** Analyse un flux XMLTV ; [now] fixe la fenêtre gardée (tests). */
    fun parse(input: InputStream, now: Long = nowEpoch()): List<XCh> {
        val lo = now - 6 * 3600; val hi = now + 4 * 86400
        val chs = LinkedHashMap<String, XCh>()
        var sawTv = false
        val h = object : DefaultHandler() {
            var inCh: XCh? = null
            var pCh: XCh? = null; var pSt = 0L; var pEn = 0L
            var title = ""; var desc = ""; var sub = ""; var epOnscreen = ""; var epNs = ""; var epSys = ""
            val txt = StringBuilder(); var cap = false
            override fun resolveEntity(publicId: String?, systemId: String?) = InputSource(StringReader(""))
            override fun startElement(uri: String?, local: String?, q: String, a: Attributes) {
                when (q) {
                    "tv" -> sawTv = true
                    "channel" -> a.getValue("id")?.takeIf { it.isNotEmpty() }?.let { inCh = chs.getOrPut(it) { XCh(it) } }
                    "programme" -> {
                        val id = a.getValue("channel").orEmpty()
                        val st = time(a.getValue("start")); val en = time(a.getValue("stop"))
                        if (id.isNotEmpty() && st > 0 && en > st && en > lo && st < hi) {
                            pCh = chs.getOrPut(id) { XCh(id) }; pSt = st; pEn = en
                            title = ""; desc = ""; sub = ""; epOnscreen = ""; epNs = ""
                        } else pCh = null
                    }
                    "display-name", "title", "desc", "sub-title" -> { txt.setLength(0); cap = inCh != null || pCh != null }
                    "episode-num" -> { txt.setLength(0); cap = pCh != null; epSys = a.getValue("system").orEmpty() }
                }
            }
            override fun characters(ch: CharArray, start: Int, length: Int) {
                if (cap && txt.length < 4096) txt.append(ch, start, minOf(length, 4096 - txt.length))
            }
            override fun endElement(uri: String?, local: String?, q: String) {
                val v = if (cap) txt.toString().trim() else ""
                cap = false
                when (q) {
                    "channel" -> inCh = null
                    "display-name" -> inCh?.let { c ->
                        if (c.name.isEmpty()) c.name = v
                        val k = normKey(v)
                        if (k.isNotEmpty() && c.keys.size < 4 && k !in c.keys) c.keys += k
                    }
                    "title" -> if (pCh != null && title.isEmpty()) title = v
                    "desc" -> if (pCh != null && desc.isEmpty()) desc = v
                    "sub-title" -> if (pCh != null && sub.isEmpty()) sub = v
                    "episode-num" -> if (pCh != null) {
                        if (epSys == "onscreen" && epOnscreen.isEmpty()) epOnscreen = v
                        else if (epSys == "xmltv_ns" && epNs.isEmpty()) epNs = nsEpisode(v)
                    }
                    "programme" -> pCh?.let { c ->
                        val epn = epOnscreen.ifEmpty { epNs }
                        val ep = if (sub.isNotEmpty() && epn.isNotEmpty()) "$sub ($epn)" else sub.ifEmpty { epn }
                        c.progs += Prog(pSt, pEn, title, ep.ifEmpty { null }, desc.ifEmpty { null })
                        pCh = null
                    }
                }
            }
        }
        val f = SAXParserFactory.newInstance()
        runCatching { f.setFeature("http://apache.org/xml/features/nonvalidating/load-external-dtd", false) }
        runCatching { f.setFeature("http://xml.org/sax/features/external-general-entities", false) }
        try {
            f.newSAXParser().parse(InputSource(input), h)
        } catch (e: org.xml.sax.SAXException) {
            // document tronqué ou mal formé : on garde ce qui a été lu
            if (chs.values.none { it.progs.isNotEmpty() }) throw XmltvException(e.message ?: "XML")
        }
        if (!sawTv) throw XmltvException(App.instanceOrNull()?.getString(R.string.xmltv_err_not) ?: "not XMLTV")
        // tri par heure, chevauchements retirés, chaînes sans programme supprimées
        val out = ArrayList<XCh>()
        for (c in chs.values) {
            if (c.progs.isEmpty()) continue
            c.progs.sortBy { it.start }
            val k = ArrayList<Prog>(c.progs.size)
            for (p in c.progs) if (k.isEmpty() || p.start >= k.last().end) k += p
            c.progs.clear(); c.progs.addAll(k)
            if (c.name.isEmpty()) c.name = c.id
            out += c
        }
        return out
    }

    /** xmltv_ns « s.e.p » compté depuis 0 → « S01E02 » ou « E02 ». */
    fun nsEpisode(v: String): String {
        val parts = v.split('.')
        val se = parts.getOrNull(0)?.trim()?.substringBefore('/')?.toIntOrNull()
        val ep = parts.getOrNull(1)?.trim()?.substringBefore('/')?.toIntOrNull()
        return when {
            se != null && ep != null -> "S%02dE%02d".format(se + 1, ep + 1)
            ep != null -> "E%02d".format(ep + 1)
            else -> ""
        }
    }

    /**
     * Relie chaque chaîne de la playlist à une chaîne du guide : tvg-id, puis nom normalisé (tvg-name, nom),
     * puis début de nom d'au moins 6 caractères (nom tronqué par le tuner : « TF1 Séries Fil »).
     */
    fun map(list: List<Channel>, guide: List<XCh>): Map<String, XCh> {
        val byId = HashMap<String, XCh>()
        for (g in guide) byId.putIfAbsent(g.id.lowercase(), g)
        val byKey = HashMap<String, XCh>()
        for (g in guide) for (k in g.keys) byKey.putIfAbsent(k, g)
        val res = HashMap<String, XCh>()
        for (c in list) {
            var g = if (c.tvgId.isNotEmpty()) byId[c.tvgId.lowercase()] else null
            if (g == null) {
                val nk = listOf(c.tvgName, c.name).filter { it.isNotEmpty() }.map { normKey(it) }.filter { it.isNotEmpty() }
                g = nk.firstNotNullOfOrNull { byKey[it] }
                if (g == null) g = guide.firstOrNull { x -> x.keys.any { k -> nk.any { it.length >= 6 && k.startsWith(it) } } }
            }
            if (g != null) res[c.url] = g
        }
        return res
    }
}
