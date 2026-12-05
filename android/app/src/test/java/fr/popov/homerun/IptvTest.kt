package fr.popov.homerun

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** Playlists IPTV : lecture M3U, groupes, liens web, guide du pays (↔ ParseM3U, BuildGroups, PickTvg). */
class IptvTest {
    private val m3u = """
        #EXTM3U x-tvg-url="https://ex.org/epg_DE1.xml.gz, https://ex.org/epg_FR1.xml.gz,https://ex.org/epg_US1.xml.gz"
        #EXTINF:-1 tvg-id="TF1.fr" tvg-name="TF1" tvg-country="FR" group-title="France",TF1, la une
        http://iptv.example/tf1.m3u8
        #EXTINF:-1 tvg-id="ARD.de" tvg-country="DE;AT" group-title="Deutschland",Das Erste
        http://iptv.example/ard.m3u8
        #EXTINF:-1 group-title="France",Chaîne YouTube
        https://www.youtube.com/watch?v=abc
        #EXTINF:-1,Sans groupe
        http://iptv.example/x.ts
    """.trimIndent()

    @Test fun parse() {
        val p = Playlist.parseFull(m3u)
        assertEquals(4, p.channels.size)
        val tf1 = p.channels[0]
        assertEquals("TF1, la une", tf1.name)
        assertEquals("France", tf1.group)
        assertEquals("TF1.fr", tf1.tvgId)
        assertEquals("TF1", tf1.tvgName)
        assertEquals("FR", tf1.country)
        assertTrue(p.channels[2].web)
        assertFalse(tf1.web)
        assertTrue(p.tvg.startsWith("https://ex.org/epg_DE1"))
    }

    @Test fun hdhomerunLineup() {
        val l = Playlist.parse("#EXTM3U\n#EXTINF:-1 channel-number=\"5.1\",5.1 KTVU\nhttp://192.168.1.90:5004/auto/v5.1\n")
        assertEquals("5.1", l[0].num)
        assertEquals("KTVU", l[0].name)
        assertTrue(Iptv.groups(l).isEmpty())
        assertTrue(Iptv.isTuner(l[0].url))
    }

    @Test fun groupsAndFilter() {
        val all = Playlist.parse(m3u)
        val g = Iptv.groups(all)
        assertEquals(listOf("France", "Deutschland", Iptv.NONE), g)
        // web masqué : France = TF1 seule
        assertEquals(listOf("TF1, la une"), Iptv.visible(all, g, "France", false).map { it.name })
        assertEquals(2, Iptv.visible(all, g, "France", true).size)
        assertEquals(3, Iptv.visible(all, g, Iptv.ALL, false).size)
        assertEquals(3, Iptv.visible(all, g, "", false).size)
        val (cnt, n) = Iptv.counts(all, false)
        assertEquals(3, n); assertEquals(1, cnt["France"])
    }

    @Test fun defaultGroupFromCountry() {
        val all = Playlist.parse(m3u)
        val g = Iptv.groups(all)
        assertEquals("France", Iptv.pick(all, g, "", "FR", false))
        assertEquals("Deutschland", Iptv.pick(all, g, "", "AT", false))
        assertEquals("", Iptv.pick(all, g, "", "JP", false))
        assertEquals(Iptv.ALL, Iptv.pick(all, g, Iptv.ALL, "FR", false))
        assertEquals("Deutschland", Iptv.pick(all, g, "Deutschland", "FR", false))
        assertEquals("France", Iptv.pick(all, g, "Disparu", "FR", false))
    }

    @Test fun tvgOfCountry() {
        val l = Playlist.parseFull(m3u).tvg
        assertEquals("https://ex.org/epg_FR1.xml.gz", Iptv.pickTvg(l, "FR"))
        assertEquals("", Iptv.pickTvg(l, "JP"))
        assertEquals("https://one.xml", Iptv.pickTvg(" https://one.xml ", "JP"))
    }
}

/** Guide SiliconDust : réponse qui n'est pas un guide, affichée lisiblement (↔ correctif Linux 3.12.1). */
class GuideUnexpectedTest {
    @Test fun unexpected() {
        val m = Guide.unexpected("\n<html>\r\n<body>Forbidden</body></html>")
        assertTrue(m, m.startsWith("réponse inattendue (") && m.endsWith("<html>  <body>Forbidden</body></html>"))
        val long = Guide.unexpected("x".repeat(500))
        assertTrue(long.endsWith("...") && long.length < 170)
    }
}

/** Chaînes renommées, masquées, réordonnées (↔ onglet Chaînes de Windows). */
class ChEditTest {
    private val l = listOf(Channel("1", "A", "u1"), Channel("2", "B", "u2"), Channel("3", "C", "u3"), Channel("4", "D", "u4"))

    @Test fun applyEdits() {
        val r = ChEdit.apply(l, ChEdit.Edits(mapOf("u2" to "Bé"), setOf("u3"), listOf("u4", "u2")))
        assertEquals(listOf("u4", "u2", "u1", "u3"), r.map { it.url })
        assertEquals("Bé", r[1].name); assertEquals("B", r[1].orig)
        assertTrue(r[3].hidden)
        assertEquals(listOf("u4", "u2", "u1"), r.filter { Iptv.listed(it, false) }.map { it.url })
    }

    @Test fun moveInShownList() {
        val all = ChEdit.apply(l, ChEdit.Edits(hidden = setOf("u2")))
        val shown = all.filter { Iptv.listed(it, false) }          // u1 u3 u4
        assertEquals(listOf("u3", "u2", "u1", "u4"), ChEdit.move(all, shown, shown[1], -1))
        assertEquals(null, ChEdit.move(all, shown, shown[0], -1))
    }
    /** Réordonner une playlist ne perd pas l'ordre mémorisé des autres playlists (défaut corrigé sous Windows). */
    @Test fun reorderKeepsOtherPlaylists() {
        val old = listOf("b2", "u2", "b1", "u1")             // b* = autre playlist
        val r = ChEdit.mergeOrder(old, listOf("u1", "u2", "u3"))
        assertEquals(listOf("u1", "u2", "u3", "b2", "b1"), r)
        val other = listOf("b1", "b2").map { Channel("", it, it) }
        assertEquals(listOf("b2", "b1"), ChEdit.apply(other, ChEdit.Edits(order = r)).map { it.url })
    }
}
