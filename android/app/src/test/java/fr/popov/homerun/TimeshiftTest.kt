package fr.popov.homerun

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.net.HttpURLConnection
import java.net.InetAddress
import java.net.ServerSocket
import java.net.URL
import kotlin.concurrent.thread

/** Pause en différé : le serveur local recopie le flux du tuner et efface ses segments (↔ src/timeshift.h). */
class TimeshiftTest {
    @Test fun relayAndCleanup() {
        val data = ByteArray(3 * 1024 * 1024) { (it * 31 + it / 7).toByte() }
        // faux tuner : un flux de 3 Mo puis fin
        val tuner = ServerSocket(0, 4, InetAddress.getByName("127.0.0.1"))
        thread(isDaemon = true) {
            tuner.accept().use { c ->
                val i = c.getInputStream(); val r = StringBuilder()
                while (!r.endsWith("\r\n\r\n")) r.append(i.read().toChar())
                val o = c.getOutputStream()
                o.write("HTTP/1.0 200 OK\r\nContent-Type: video/mp2t\r\n\r\n".toByteArray())
                o.write(data); o.flush()
            }
        }
        val dir = File(System.getProperty("java.io.tmpdir"), "ts-test-" + System.nanoTime()).apply { mkdirs() }
        assertTrue(Timeshift.start(dir))
        val u = Timeshift.playUrl("http://127.0.0.1:${tuner.localPort}/auto/v5.1")

        // ancienne adresse (autre génération) : refusée
        val old = u.substringBeforeLast('/') + "/0"
        assertEquals(404, (URL(old).openConnection() as HttpURLConnection).responseCode)

        val c = URL(u).openConnection() as HttpURLConnection
        assertEquals(200, c.responseCode)
        val got = c.inputStream.use { it.readBytes() }
        assertArrayEquals(data, got)
        Thread.sleep(300)
        assertEquals(0, dir.listFiles()!!.size)          // segments effacés une fois lus
        assertEquals("05:12", Timeshift.fmt(312_000))
        assertEquals("1:02:03", Timeshift.fmt(3_723_000))
        tuner.close(); dir.delete()
    }
}
