package fr.popov.homerun

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress

/** Détection du HDHomeRun : paquet, CRC, réponse, et recherche contre un faux tuner UDP local. */
class DiscoverTest {
    private fun bytes(vararg v: Int) = ByteArray(v.size) { v[it].toByte() }

    // Valeurs de référence calculées à part (Python, zlib.crc32)
    private val request = bytes(0x00, 0x02, 0x00, 0x0C, 0x01, 0x04, 0xFF, 0xFF, 0xFF, 0xFF, 0x02, 0x04, 0xFF, 0xFF, 0xFF, 0xFF,
        0x73, 0xCC, 0x7D, 0x8F)
    private val reply = bytes(0x00, 0x03, 0x00, 0x0C, 0x01, 0x04, 0x00, 0x00, 0x00, 0x01, 0x02, 0x04, 0x10, 0x20, 0x30, 0x40,
        0x59, 0xCD, 0xF1, 0x93)

    @Test fun packet() = assertArrayEquals(request, Discover.packet())

    @Test fun replyCheck() {
        assertTrue(Discover.replyOk(reply, reply.size))
        assertFalse(Discover.replyOk(request, request.size))                 // une demande n'est pas une réponse
        val bad = reply.copyOf().also { it[19] = 0 }
        assertFalse(Discover.replyOk(bad, bad.size))                         // CRC faux
        assertFalse(Discover.replyOk(reply, 10))                             // tronquée
    }

    @Test fun findLocalFakeTuner() {
        DatagramSocket(0, InetAddress.getLoopbackAddress()).use { fake ->
            val t = Thread {
                val buf = ByteArray(64)
                runCatching {
                    while (true) {
                        val p = DatagramPacket(buf, buf.size)
                        fake.receive(p)
                        if (p.data.copyOf(p.length).contentEquals(request))
                            fake.send(DatagramPacket(reply, reply.size, p.address, p.port))
                    }
                }
            }.apply { isDaemon = true; start() }
            val found = Discover.find(listOf(InetAddress.getLoopbackAddress()), fake.localPort)
            assertEquals(listOf("127.0.0.1"), found.map { it.ip })
            assertEquals("http://127.0.0.1/lineup.m3u", found[0].playlist)
            t.interrupt()
        }
    }

    /** Vrai réseau, seulement sur demande : HDHR_LIVE=1 ./gradlew testReleaseUnitTest */
    @Test fun liveNetwork() {
        if (System.getenv("HDHR_LIVE") != "1") return
        val found = Discover.find()
        println("HDHomeRun trouvés : " + found.joinToString { "${it.ip} ${it.model} ${it.id}" })
        assertTrue(found.isNotEmpty())
    }
}
