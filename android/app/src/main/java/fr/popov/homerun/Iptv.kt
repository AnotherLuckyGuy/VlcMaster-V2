package fr.popov.homerun

/**
 * Playlists IPTV (Free-TV…) : filtre par groupe (group-title), liens web masqués, guide du pays.
 * Fonctions pures (testées) ; l'interface est dans MainActivity.
 *                       (↔ BuildGroups, RebuildVisible, IsWebLink, PickTvg de src/vlcmaster.c)
 */
object Iptv {
    /** Clé des chaînes sans groupe. */
    const val NONE = "\u0001"
    /** Groupe choisi = « Toutes les chaînes » (choix explicite, à distinguer de « jamais choisi » = ""). */
    const val ALL = "*"

    private val webHosts = listOf("youtube.com", "youtu.be", "dailymotion.com", "dai.ly", "twitch.tv")

    /** Lien vers une page de site vidéo (pas un flux) : libVLC ne sait généralement pas le lire. */
    fun isWebLink(url: String): Boolean {
        val l = url.lowercase()
        return webHosts.any { it in l }
    }

    fun key(c: Channel): String = c.group.ifEmpty { NONE }

    /** Chaîne listée (hors filtre de groupe) : liens web masqués sauf demande. */
    fun listed(c: Channel, showWeb: Boolean): Boolean = !c.hidden && (showWeb || !c.web)

    /** Groupes de la playlist dans l'ordre d'apparition ; vide si moins de 2 groupes ou aucun nommé. */
    fun groups(all: List<Channel>): List<String> {
        val g = LinkedHashSet<String>()
        var named = false
        for (c in all) { g += key(c); if (c.group.isNotEmpty()) named = true }
        return if (!named || g.size < 2) emptyList() else g.toList()
    }

    /**
     * Groupe à afficher : le choix mémorisé s'il existe dans la playlist (ou « * ») ; sinon (premier
     * chargement, groupe disparu) celui des chaînes du pays de l'utilisateur (tvg-country), sinon tous.
     */
    fun pick(all: List<Channel>, groups: List<String>, saved: String, country: String, showWeb: Boolean): String {
        if (groups.isEmpty()) return ""
        if (saved == ALL || saved in groups) return saved
        if (country.length != 2) return ""
        for (c in all) {
            if (!listed(c, showWeb) || c.group.isEmpty()) continue
            if (hasCountry(c.country, country)) return c.group
        }
        return ""
    }

    /** « FR;BE » contient-il « fr » ? */
    fun hasCountry(list: String, cc: String): Boolean =
        list.split(';', ',', ' ').any { it.trim().equals(cc, true) }

    /** Chaînes affichées : listées et du groupe choisi (« » ou « * » = toutes). */
    fun visible(all: List<Channel>, groups: List<String>, group: String, showWeb: Boolean): List<Channel> {
        val on = groups.isNotEmpty() && group.isNotEmpty() && group != ALL
        return all.filter { listed(it, showWeb) && (!on || key(it) == group) }
    }

    /** Nombre de chaînes listées par groupe, et en tout. */
    fun counts(all: List<Channel>, showWeb: Boolean): Pair<Map<String, Int>, Int> {
        val m = HashMap<String, Int>()
        var n = 0
        for (c in all) if (listed(c, showWeb)) { n++; m[key(c)] = (m[key(c)] ?: 0) + 1 }
        return m to n
    }

    /**
     * Guide annoncé par la playlist : une adresse, ou une liste séparée par des virgules (Free-TV en annonce
     * une par pays) dont on prend celle du pays de l'utilisateur (« …_FR1.xml.gz »), sinon aucune.
     */
    fun pickTvg(list: String, country: String): String {
        if (',' !in list) return list.trim()
        if (country.length != 2) return ""
        for (raw in list.split(',')) {
            val u = raw.trim()
            for (i in 0 until u.length - 2) {
                val c = u[i]
                if ((c == '_' || c == '-' || c == '/') && u.regionMatches(i + 1, country, 0, 2, true) &&
                    (i + 3 >= u.length || !u[i + 3].isLetter())) return u
            }
        }
        return ""
    }

    /** Flux d'un tuner HDHomeRun (pas une chaîne IPTV) ? */
    fun isTuner(url: String): Boolean = ":5004/auto/" in url
}
