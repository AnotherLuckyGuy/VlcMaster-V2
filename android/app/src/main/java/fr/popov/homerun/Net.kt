package fr.popov.homerun

import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL

/** Requêtes HTTP simples (à appeler hors du thread principal). */
object Net {
    const val UA = "HomeRunPlayer-Android/" + BuildConfig.VERSION_NAME

    fun open(url: String, method: String = "GET", timeout: Int = 8000): HttpURLConnection {
        val c = URL(url).openConnection() as HttpURLConnection
        c.requestMethod = method
        c.connectTimeout = timeout
        c.readTimeout = timeout
        c.setRequestProperty("User-Agent", UA)
        c.instanceFollowRedirects = true
        return c
    }

    @Throws(IOException::class)
    fun get(url: String, timeout: Int = 8000): String = request(url, "GET", timeout)

    @Throws(IOException::class)
    fun post(url: String, timeout: Int = 8000): String = request(url, "POST", timeout)

    private fun request(url: String, method: String, timeout: Int): String {
        val c = open(url, method, timeout)
        try {
            if (method == "POST") {
                c.doOutput = true
                c.setFixedLengthStreamingMode(0)
                c.outputStream.close()
            }
            val code = c.responseCode
            if (code !in 200..299) throw IOException("HTTP $code")
            return c.inputStream.use { it.readBytes().toString(Charsets.UTF_8) }
        } finally {
            c.disconnect()
        }
    }
}

/** Une chaîne de la playlist (group-title, tvg-id, tvg-name, tvg-country pour les playlists IPTV). */
data class Channel(val num: String, val name: String, val url: String, val group: String = "",
                   val tvgId: String = "", val tvgName: String = "", val country: String = "",
                   /** nom donné par la playlist (avant renommage) ; chaîne masquée de la liste */
                   val orig: String = name, val hidden: Boolean = false) {
    val label: String get() = if (num.isNotEmpty()) "$num  $name" else name
    /** Lien vers une page YouTube / Dailymotion / Twitch (pas un flux : souvent illisible). */
    val web: Boolean get() = Iptv.isWebLink(url)
}

/** Playlist lue : chaînes et guide XMLTV annoncé (url-tvg / x-tvg-url du #EXTM3U, liste brute). */
class Parsed(val channels: List<Channel>, val tvg: String)

/** Lecture d'une playlist M3U (lineup.m3u du HDHomeRun, ou playlist IPTV).   (↔ ParseM3U de src/vlcmaster.c) */
object Playlist {
    private val reUrlNum = Regex("/v(\\d+(?:\\.\\d+)?)")

    /** Valeur d'un attribut d'une ligne #EXTINF / #EXTM3U (ex. tvg-chno="5"). */
    fun attr(line: String, name: String): String {
        val i = line.indexOf("$name=\"")
        if (i < 0) return ""
        val st = i + name.length + 2
        val e = line.indexOf('"', st)
        return if (e < 0) line.substring(st) else line.substring(st, e)
    }

    fun parse(text: String): List<Channel> = parseFull(text).channels

    fun parseFull(text: String): Parsed {
        val out = ArrayList<Channel>()
        var tvg = ""
        var name = ""; var num = ""; var grp = ""; var tid = ""; var tnm = ""; var cty = ""
        for (raw in text.lineSequence()) {
            val line = raw.trim().removePrefix("\uFEFF").trim()
            if (line.isEmpty()) continue
            if (line.startsWith("#EXTM3U", true)) {
                if (tvg.isEmpty()) tvg = attr(line, "url-tvg").ifEmpty { attr(line, "x-tvg-url") }
            } else if (line.startsWith("#EXTINF", true)) {
                num = attr(line, "channel-number").ifEmpty { attr(line, "tvg-chno") }
                grp = attr(line, "group-title"); tid = attr(line, "tvg-id")
                tnm = attr(line, "tvg-name"); cty = attr(line, "tvg-country")
                // nom : après la première virgule hors guillemets
                var q = false; var k = 7
                while (k < line.length) { val c = line[k]; if (c == '"') q = !q else if (c == ',' && !q) break; k++ }
                name = if (k < line.length) line.substring(k + 1).trim() else ""
                if (name.isEmpty()) name = tnm
            } else if (!line.startsWith("#")) {
                if (num.isEmpty()) num = reUrlNum.find(line)?.groupValues?.get(1) ?: ""
                if (name.isEmpty()) name = line.substringAfterLast('/')
                // « 1 TF1 » : numéro en tête du nom (format HDHomeRun)
                if (num.isNotEmpty() && name.startsWith("$num ")) name = name.removePrefix("$num ").trim()
                out += Channel(num, name, line, grp, tid, tnm, cty)
                name = ""; num = ""; grp = ""; tid = ""; tnm = ""; cty = ""
            }
        }
        return Parsed(out, tvg)
    }

    fun loadFull(url: String): Parsed = parseFull(Net.get(url, 15000))
    fun load(url: String): List<Channel> = loadFull(url).channels
}
