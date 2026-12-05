package fr.popov.homerun

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject

/**
 * Chaînes renommées, masquées, réordonnées (↔ onglet Chaînes de la version Windows : sections [Noms],
 * [Masquees], [Ordre] de l'INI).  Repérées par leur adresse ; gardées d'une playlist à l'autre.
 */
object ChEdit {
    class Edits(val names: Map<String, String> = emptyMap(), val hidden: Set<String> = emptySet(),
                val order: List<String> = emptyList())

    /** Applique noms, masquage et ordre : ordre choisi d'abord, puis ordre de la playlist. */
    fun apply(list: List<Channel>, e: Edits): List<Channel> {
        val pos = HashMap<String, Int>().apply { e.order.forEachIndexed { i, u -> getOrPut(u) { i } } }
        return list.mapIndexed { i, c -> i to c }
            .sortedBy { (i, c) -> pos[c.url] ?: (1_000_000 + i) }
            .map { (_, c) -> c.copy(name = e.names[c.url] ?: c.orig, hidden = c.url in e.hidden) }
    }

    /** Nouvel ordre après avoir déplacé [c] de [delta] places parmi les chaînes [shown] (liste affichée). */
    fun move(all: List<Channel>, shown: List<Channel>, c: Channel, delta: Int): List<String>? {
        val i = shown.indexOfFirst { it.url == c.url }
        val j = i + delta
        if (i < 0 || j !in shown.indices) return null
        val urls = all.map { it.url }.toMutableList()
        val a = urls.indexOf(c.url); val b = urls.indexOf(shown[j].url)
        if (a < 0 || b < 0) return null
        urls[a] = shown[j].url; urls[b] = c.url
        return urls
    }

    fun load(ctx: Context): Edits {
        val sp = Prefs.get(ctx).sp
        val n = runCatching { JSONObject(sp.getString("ch_names", "{}")!!) }.getOrDefault(JSONObject())
        val h = runCatching { JSONArray(sp.getString("ch_hidden", "[]")) }.getOrDefault(JSONArray())
        val o = runCatching { JSONArray(sp.getString("ch_order", "[]")) }.getOrDefault(JSONArray())
        return Edits(n.keys().asSequence().associateWith { n.optString(it) },
            (0 until h.length()).map { h.optString(it) }.toSet(), (0 until o.length()).map { o.optString(it) })
    }

    private fun save(ctx: Context, e: Edits) {
        val n = JSONObject(); for ((k, v) in e.names) n.put(k, v)
        Prefs.get(ctx).sp.edit().putString("ch_names", n.toString())
            .putString("ch_hidden", JSONArray(e.hidden.toList()).toString())
            .putString("ch_order", JSONArray(e.order).toString()).apply()
    }

    /** Renomme (nom vide ou identique à l'original = nom d'origine). */
    fun rename(ctx: Context, c: Channel, name: String) {
        val e = load(ctx)
        val m = e.names.toMutableMap()
        if (name.isBlank() || name.trim() == c.orig) m.remove(c.url) else m[c.url] = name.trim()
        save(ctx, Edits(m, e.hidden, e.order))
    }

    fun hide(ctx: Context, url: String, hide: Boolean) {
        val e = load(ctx)
        save(ctx, Edits(e.names, if (hide) e.hidden + url else e.hidden - url, e.order))
    }

    fun showAll(ctx: Context) { val e = load(ctx); save(ctx, Edits(e.names, emptySet(), e.order)) }

    /**
     * Nouvel ordre de la playlist courante, fusionné avec l'ordre mémorisé : les chaînes des autres
     * playlists (adresses absentes de [order]) gardent leur ordre relatif.
     */
    fun mergeOrder(old: List<String>, order: List<String>): List<String> {
        val cur = order.toHashSet()
        return order + old.filter { it !in cur }
    }

    fun setOrder(ctx: Context, order: List<String>) {
        val e = load(ctx)
        save(ctx, Edits(e.names, e.hidden, mergeOrder(e.order, order)))
    }
}
