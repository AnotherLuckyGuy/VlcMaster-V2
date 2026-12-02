package fr.popov.homerun

import android.content.Context
import android.util.Log
import org.videolan.libvlc.interfaces.IMedia
import java.io.File
import java.io.InputStream
import java.net.InetAddress
import java.net.ServerSocket
import java.net.Socket
import java.util.concurrent.atomic.AtomicInteger

/**
 * Son des chaînes ATSC 3.0 (États-Unis) : Dolby AC-4, que libVLC 3 ne décode pas (image sans son).
 *
 * ffmpeg (librempeg, qui contient un décodeur AC-4) est inclus dans l'APK : jniLibs/<abi>/libffmpeg_ac4.so,
 * installé par Android dans nativeLibraryDir (seul endroit d'où une appli peut lancer un programme
 * depuis Android 10).  Compilé par .github/workflows/ffmpeg-ac4-android.yml ; licence AGPL v3+ et
 * source dans assets/ffmpeg-ac4/.
 *
 *  - Détection : quelques secondes après le début de la lecture, image présente mais aucune piste son
 *    d'un codec que VLC sait lire → la chaîne (son URL) est notée comme AC-4.
 *  - Relais (option activée) : ffmpeg lit le flux du tuner, garde l'image et convertit le son en AC-3 ;
 *    un petit serveur HTTP local (127.0.0.1) passe le résultat à libVLC.  Image principale seulement.
 *                                                                              (↔ src/ac4.h)
 */
object Ac4 {
    private const val TAG = "HomeRun-AC4"
    private const val KEY_ON = "ac4"
    private const val KEY_CHANNELS = "ac4_channels"

    /** Exécutable ffmpeg inclus dans l'APK (absent d'une compilation locale sans le workflow). */
    fun binary(ctx: Context): File? =
        File(ctx.applicationInfo.nativeLibraryDir, "libffmpeg_ac4.so").takeIf { it.isFile }

    fun enabled(ctx: Context) = Prefs.get(ctx).sp.getBoolean(KEY_ON, false)

    fun known(ctx: Context, url: String) = url in Prefs.get(ctx).sp.getStringSet(KEY_CHANNELS, emptySet())!!
    fun remember(ctx: Context, url: String) {
        val sp = Prefs.get(ctx).sp
        val s = HashSet(sp.getStringSet(KEY_CHANNELS, emptySet())!!)
        if (s.add(url)) sp.edit().putStringSet(KEY_CHANNELS, s).apply()
    }

    /** Licence / source de ffmpeg (assets/ffmpeg-ac4/), ou null. */
    fun notice(ctx: Context, name: String): String? =
        runCatching { ctx.assets.open("ffmpeg-ac4/$name").use { it.readBytes().toString(Charsets.UTF_8) } }.getOrNull()

    // ------------------------------------------------------------------ détection

    private fun fcc(s: String) = s[0].code or (s[1].code shl 8) or (s[2].code shl 16) or (s[3].code shl 24)
    private val audioOk = listOf("mp4a", "a52 ", "eac3", "mpga", "mp3 ", "mp2 ", "lpcm", "araw", "dts ", "opus",
        "vorb", "flac", "alac", "mlp ", "trhd", "s16l", "s16b", "f32l").map(::fcc).toSet()

    /** Image présente et aucune piste son lisible par VLC ? */
    fun looksLikeAc4(m: IMedia?): Boolean {
        m ?: return false
        var video = 0; var audio = 0
        for (i in 0 until m.trackCount) {
            val t = m.getTrack(i) ?: continue
            when (t.type) {
                IMedia.Track.Type.Video -> video++
                IMedia.Track.Type.Audio -> if (t.fourcc in audioOk) audio++
            }
        }
        return video > 0 && audio == 0
    }

    // ------------------------------------------------------------------ relais

    private val gen = AtomicInteger(0)
    @Volatile private var server: ServerSocket? = null
    @Volatile private var src: String = ""
    @Volatile private var bin: File? = null
    @Volatile private var logFile: File? = null
    private var proc: Process? = null
    private val lock = Any()

    /** Adresse locale à donner à libVLC si cette chaîne passe par ffmpeg, sinon null (relais arrêté). */
    fun playUrl(ctx: Context, url: String): String? {
        val b = binary(ctx)
        if (!enabled(ctx) || b == null || !known(ctx, url) || !serverUp()) { stop(); return null }
        bin = b
        logFile = File(ctx.cacheDir, "ffmpeg-ac4.log")
        src = url
        val g = gen.incrementAndGet()
        kill()
        return "http://127.0.0.1:${server!!.localPort}/ac4/$g"
    }

    /** Zapping vers une chaîne normale, arrêt, fermeture. */
    fun stop() {
        gen.incrementAndGet()
        kill()
    }

    private fun kill() = synchronized(lock) { proc?.destroy(); proc = null }

    private fun serverUp(): Boolean {
        if (server != null) return true
        return try {
            val s = ServerSocket(0, 4, InetAddress.getByName("127.0.0.1"))
            server = s
            Thread({
                while (true) {
                    val c = try { s.accept() } catch (e: Exception) { break }
                    Thread({ client(c) }, "ac4-client").start()
                }
            }, "ac4-server").apply { isDaemon = true }.start()
            true
        } catch (e: Exception) { Log.w(TAG, "serveur local : $e"); false }
    }

    /** Une connexion de libVLC : « GET /ac4/<gen> », puis le flux converti jusqu'à la fin ou au zapping. */
    private fun client(s: Socket) {
        s.use { sock ->
            val req = readHead(sock.getInputStream())
            val g = Regex("^GET /ac4/(\\d+)").find(req)?.groupValues?.get(1)?.toIntOrNull()
            val out = sock.getOutputStream()
            if (g == null || g != gen.get()) {
                out.write("HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n".toByteArray()); return
            }
            val p = spawn() ?: run {
                out.write("HTTP/1.0 503 Service Unavailable\r\nContent-Length: 0\r\n\r\n".toByteArray()); return
            }
            try {
                out.write("HTTP/1.0 200 OK\r\nContent-Type: video/mp2t\r\nCache-Control: no-cache\r\n\r\n".toByteArray())
                val buf = ByteArray(188 * 512)
                val inp = p.inputStream
                while (g == gen.get()) {
                    val n = inp.read(buf)
                    if (n < 0) break
                    out.write(buf, 0, n)
                }
            } catch (_: Exception) {
                // libVLC a fermé la connexion (zapping, arrêt)
            } finally {
                synchronized(lock) { if (proc === p) proc = null }
                p.destroy()
            }
        }
    }

    private fun readHead(i: InputStream): String {
        val sb = StringBuilder()
        while (sb.length < 4096) {
            val c = i.read()
            if (c < 0) break
            sb.append(c.toChar())
            if (sb.endsWith("\r\n\r\n")) break
        }
        return sb.toString()
    }

    private fun spawn(): Process? {
        val b = bin ?: return null
        val cmd = listOf(b.absolutePath, "-hide_banner", "-nostdin", "-loglevel", "warning",
            "-fflags", "+genpts+discardcorrupt", "-probesize", "5000000", "-analyzeduration", "3000000",
            "-i", src, "-map", "0:v:0?", "-map", "0:a?", "-c:v", "copy", "-c:a", "ac3", "-b:a", "384k",
            "-f", "mpegts", "pipe:1")
        return try {
            // (ProcessBuilder.Redirect n'existe qu'à partir d'Android 8 : entrée fermée, erreurs vidées à la main)
            val p = ProcessBuilder(cmd).start()
            runCatching { p.outputStream.close() }
            val log = logFile
            Thread({
                runCatching {
                    p.errorStream.use { e ->
                        if (log != null) log.outputStream().use { e.copyTo(it) }
                        else { val b = ByteArray(4096); while (e.read(b) >= 0) Unit }
                    }
                }
            }, "ac4-log").apply { isDaemon = true }.start()
            synchronized(lock) { proc?.destroy(); proc = p }
            Log.i(TAG, "ffmpeg lancé : $src")
            p
        } catch (e: Exception) { Log.w(TAG, "ffmpeg : $e"); null }
    }
}
