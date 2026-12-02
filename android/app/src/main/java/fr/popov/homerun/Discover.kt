package fr.popov.homerun

import org.json.JSONObject
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.Inet4Address
import java.net.InetAddress
import java.net.NetworkInterface
import java.net.SocketTimeoutException
import java.util.zip.CRC32

/**
 * Détection des HDHomeRun du réseau local (bouton « Détecter le HDHomeRun » de Paramètres,
 * et automatiquement au démarrage si l'adresse par défaut ne répond pas).     (↔ src/discover.h)
 *
 * Protocole de découverte de SiliconDust : un paquet UDP diffusé sur le port 65001 (« qui est là ? »,
 * type 0x0002, tous types d'appareils), auquel chaque HDHomeRun répond (type 0x0003) depuis son
 * adresse IP.  Le paquet part vers 255.255.255.255 et vers l'adresse de diffusion de chaque
 * interface réseau.  Chaque réponse est confirmée en lisant http://IP/discover.json.  Tout reste
 * sur le réseau local.  À appeler hors du thread principal (≈ 2 s).
 */
object Discover {
    const val PORT = 65001

    data class Tuner(val ip: String, val model: String, val name: String, val id: String) {
        val label: String get() = name.ifEmpty { model.ifEmpty { "HDHomeRun" } }
        val playlist: String get() = "http://$ip/lineup.m3u"
    }

    private fun crc(b: ByteArray, n: Int): Long = CRC32().apply { update(b, 0, n) }.value

    /** Paquet « découverte » : type, longueur, balises type d'appareil et identifiant = joker, CRC32. */
    fun packet(): ByteArray {
        val body = byteArrayOf(0x01, 0x04, -1, -1, -1, -1,     // type d'appareil : tous
                               0x02, 0x04, -1, -1, -1, -1)     // identifiant : tous
        val b = ByteArray(4 + body.size + 4)
        b[0] = 0x00; b[1] = 0x02; b[2] = 0x00; b[3] = body.size.toByte()
        body.copyInto(b, 4)
        val c = crc(b, 4 + body.size)
        for (k in 0 until 4) b[4 + body.size + k] = (c shr (8 * k)).toByte()     // petit-boutiste
        return b
    }

    /** Réponse valide d'un HDHomeRun ? (type 0x0003 et CRC correct) */
    fun replyOk(b: ByteArray, n: Int): Boolean {
        if (n < 8 || b[0].toInt() != 0x00 || b[1].toInt() != 0x03) return false
        val len = ((b[2].toInt() and 0xFF) shl 8) or (b[3].toInt() and 0xFF)
        if (4 + len + 4 > n) return false
        val c = crc(b, 4 + len)
        for (k in 0 until 4) if ((b[4 + len + k].toInt() and 0xFF).toLong() != ((c shr (8 * k)) and 0xFF)) return false
        return true
    }

    /** Adresses de diffusion : 255.255.255.255 et celle de chaque interface IPv4 active. */
    private fun broadcasts(): List<InetAddress> {
        val l = arrayListOf<InetAddress>(InetAddress.getByName("255.255.255.255"))
        runCatching {
            for (ni in NetworkInterface.getNetworkInterfaces()) {
                if (!ni.isUp || ni.isLoopback) continue
                for (ia in ni.interfaceAddresses) {
                    val bc = ia.broadcast ?: continue
                    if (ia.address is Inet4Address && bc !in l) l += bc
                }
            }
        }
        return l
    }

    /**
     * Cherche les HDHomeRun : deux envois de ~1 s chacun, puis confirmation par discover.json.
     * [targets] et [port] remplacent les adresses de diffusion (tests avec un faux tuner).
     */
    fun find(targets: List<InetAddress>? = null, port: Int = PORT): List<Tuner> {
        val ips = LinkedHashSet<String>()
        runCatching {
            DatagramSocket().use { s ->
                s.broadcast = true
                val pk = packet()
                val dest = targets ?: broadcasts()
                val buf = ByteArray(2048)
                repeat(2) {                                  // deux envois (paquet UDP perdu)
                    for (a in dest) runCatching { s.send(DatagramPacket(pk, pk.size, a, port)) }
                    val end = System.currentTimeMillis() + 1000
                    while (true) {
                        val left = end - System.currentTimeMillis()
                        if (left <= 0) break
                        s.soTimeout = left.toInt()
                        val p = DatagramPacket(buf, buf.size)
                        try { s.receive(p) } catch (_: SocketTimeoutException) { break }
                        if (replyOk(p.data, p.length) && ips.size < 8) p.address.hostAddress?.let { ips += it }
                    }
                }
            }
        }
        // Confirmation et nom de chaque tuner (discover.json) ; un appareil qui ne répond pas est gardé tel quel.
        return ips.map { ip ->
            val j = runCatching { JSONObject(Net.get("http://$ip/discover.json", 4000)) }.getOrNull()
            Tuner(ip, j?.optString("ModelNumber").orEmpty(), j?.optString("FriendlyName").orEmpty(), j?.optString("DeviceID").orEmpty())
        }
    }
}

/** Résultat de la détection à l'écran : un tuner = adopté ; plusieurs = choix ; aucun = message. */
object DiscoverUi {
    fun show(ctx: android.content.Context, found: List<Discover.Tuner>, quietIfNone: Boolean = false,
             onAdopt: (Discover.Tuner) -> Unit) {
        when {
            found.size == 1 -> onAdopt(found[0])
            found.size > 1 -> androidx.appcompat.app.AlertDialog.Builder(ctx).setTitle(R.string.disc_choose)
                .setItems(found.map { "${it.label}  —  ${it.ip}" + if (it.model.isNotEmpty() && it.model != it.label) "  ·  ${it.model}" else "" }
                    .toTypedArray()) { _, w -> onAdopt(found[w]) }
                .setNegativeButton(android.R.string.cancel, null).show()
            !quietIfNone -> androidx.appcompat.app.AlertDialog.Builder(ctx).setTitle(R.string.disc_detect)
                .setMessage(R.string.disc_none).setPositiveButton(android.R.string.ok, null).show()
        }
    }

    /** Adopte un tuner : sa lineup devient la playlist. */
    fun adopt(ctx: android.content.Context, t: Discover.Tuner): String {
        Prefs.get(ctx).playlistUrl = t.playlist
        return ctx.getString(R.string.disc_found, t.label, t.ip)
    }
}
