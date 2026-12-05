package fr.popov.homerun

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.util.zip.GZIPOutputStream
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

/** Guide XMLTV : heures, décompression, analyse, normalisation des noms, correspondance (↔ src/xmltv.h). */
class XmltvTest {
    private val now = 1796243400L            // 2026-12-02 20:30 UTC

    private val xml = """<?xml version="1.0" encoding="UTF-8"?>
        <!DOCTYPE tv SYSTEM "xmltv.dtd">
        <tv>
          <channel id="TF1.fr"><display-name>TF1 HD</display-name><display-name>TF1</display-name></channel>
          <channel id="C+.fr"><display-name>Canal+</display-name></channel>
          <channel id="TSF.fr"><display-name>TF1 Séries Films</display-name></channel>
          <programme start="20261202213000 +0100" stop="20261202223000 +0100" channel="TF1.fr">
            <title>Journal &amp; météo</title><sub-title>Édition</sub-title>
            <episode-num system="xmltv_ns">1.4.</episode-num><desc><![CDATA[Les <infos>]]></desc>
          </programme>
          <programme start="20261202200000 +0000" stop="20261202203000 +0000" channel="TF1.fr"><title>Avant</title></programme>
          <programme start="20261202203000 +0000" stop="20261202220000 +0000" channel="C+.fr">
            <title>Film</title><episode-num system="onscreen">S2 E5</episode-num><episode-num system="xmltv_ns">0.0.</episode-num>
          </programme>
          <programme start="20261210000000 +0000" stop="20261210010000 +0000" channel="C+.fr"><title>Trop tard</title></programme>
          <programme start="20261202200000 +0000" stop="20261202230000 +0000" channel="TSF.fr"><title>Série</title></programme>
        </tv>""".trimIndent()

    @Test fun times() {
        assertEquals(1796241600L, Xmltv.time("20261202210000 +0100"))      // 20:00 UTC
        assertEquals(1796241600L, Xmltv.time("20261202150000 -0500"))
        assertEquals(1796241600L, Xmltv.time("202612022000"))
        assertEquals(0L, Xmltv.time("2026"))
    }

    @Test fun normKey() {
        assertEquals("tf1", Xmltv.normKey("TF1 HD"))
        assertEquals("canalplus", Xmltv.normKey("Canal+"))
        assertEquals("francoisetelevision", Xmltv.normKey("Françoise Télévision"))
        assertEquals("m6", Xmltv.normKey("M6 4K"))
        assertEquals("hd", Xmltv.normKey("HD"))
        assertEquals("S01E05", Xmltv.nsEpisode("0.4."))
        assertEquals("E03", Xmltv.nsEpisode(".2."))
    }

    private fun check(bytes: ByteArray) {
        val g = Xmltv.unpack(ByteArrayInputStream(bytes)).use { Xmltv.parse(it, now) }
        assertEquals(3, g.size)
        val tf1 = g.first { it.id == "TF1.fr" }
        assertEquals("TF1 HD", tf1.name)
        assertEquals(listOf("tf1"), tf1.keys)
        assertEquals(listOf("Avant", "Journal & météo"), tf1.progs.map { it.title })   // trié par heure
        assertEquals("Édition (S02E05)", tf1.progs[1].episode)
        assertEquals("Les <infos>", tf1.progs[1].synopsis)
        val cp = g.first { it.id == "C+.fr" }
        assertEquals(1, cp.progs.size)                       // le 10/12 est hors de la fenêtre (4 jours)
        assertEquals("S2 E5", cp.progs[0].episode)
        assertNull(cp.progs[0].synopsis)
    }

    @Test fun rawGzipZip() {
        val raw = xml.toByteArray()
        check(raw)
        val gz = ByteArrayOutputStream().also { o -> GZIPOutputStream(o).use { it.write(raw) } }.toByteArray()
        check(gz)
        val zip = ByteArrayOutputStream().also { o ->
            ZipOutputStream(o).use { z ->
                z.putNextEntry(ZipEntry("lisezmoi.txt")); z.write("x".toByteArray()); z.closeEntry()
                z.putNextEntry(ZipEntry("guide.xml")); z.write(raw); z.closeEntry()
            }
        }.toByteArray()
        check(zip)
    }

    @Test fun notXmltv() {
        val r = runCatching { Xmltv.parse(ByteArrayInputStream("<html><body/></html>".toByteArray()), now) }
        assertTrue(r.exceptionOrNull() is Xmltv.XmltvException)
    }

    @Test fun mapping() {
        val g = Xmltv.parse(ByteArrayInputStream(xml.toByteArray()), now)
        val chs = listOf(
            Channel("1", "Une chaîne", "u1", tvgId = "tf1.FR"),      // tvg-id (casse ignorée)
            Channel("4", "CANAL +", "u4"),                            // nom normalisé
            Channel("20", "TF1 Séries Fil", "u20"),                   // début de nom (tronqué)
            Channel("9", "Inconnue", "u9"),
            Channel("", "x", "u10", tvgName = "Canal+ HD"),           // tvg-name
        )
        val m = Xmltv.map(chs, g)
        assertEquals("TF1.fr", m["u1"]?.id)
        assertEquals("C+.fr", m["u4"]?.id)
        assertEquals("TSF.fr", m["u20"]?.id)
        assertNull(m["u9"])
        assertEquals("C+.fr", m["u10"]?.id)
    }
}
