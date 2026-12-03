package fr.popov.homerun

import android.app.AlarmManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.os.Build
import org.json.JSONArray
import org.json.JSONObject

/**
 * Enregistrements programmés depuis le guide TV.                                  (↔ src/sched.h)
 *
 * Une programmation = chaîne (adresse, nom) + début / fin de l'émission + titre, gardée dans les
 * réglages.  Une alarme exacte (AlarmManager) démarre l'enregistrement 1 min avant le début, même appli
 * fermée ; il s'arrête à la fin + la marge réglée.  Les alarmes sont reposées au redémarrage de
 * l'appareil ; une émission déjà commencée est enregistrée tout de suite ; une programmation ratée
 * (appareil éteint) est signalée au lancement suivant.
 */
object Sched {
    data class Item(val url: String, val chName: String, val start: Long, val end: Long, val title: String) {
        val id: Int get() = (url + "|" + start).hashCode()
    }

    private const val KEY = "schedules"
    private const val LEAD = 60L                        // démarrage 1 min avant

    fun list(ctx: Context): List<Item> {
        val a = runCatching { JSONArray(Prefs.get(ctx).sp.getString(KEY, "[]")) }.getOrNull() ?: return emptyList()
        return (0 until a.length()).mapNotNull { i ->
            a.optJSONObject(i)?.let { Item(it.optString("u"), it.optString("c"), it.optLong("s"), it.optLong("e"), it.optString("t")) }
        }.sortedBy { it.start }
    }

    private fun save(ctx: Context, l: List<Item>) {
        val a = JSONArray()
        for (x in l) a.put(JSONObject().put("u", x.url).put("c", x.chName).put("s", x.start).put("e", x.end).put("t", x.title))
        Prefs.get(ctx).sp.edit().putString(KEY, a.toString()).apply()
    }

    fun find(ctx: Context, url: String, start: Long): Item? = list(ctx).firstOrNull { it.url == url && it.start == start }

    /** Programme l'émission p de la chaîne ch ; renvoie false si elle est terminée. */
    fun add(ctx: Context, ch: Channel, p: Prog): Boolean {
        val now = nowEpoch()
        if (p.end <= now) return false
        val end = p.end + Prefs.get(ctx).recMargin * 60L
        if (p.start - LEAD <= now) {                     // déjà commencée : tout de suite
            RecordService.start(ctx, ch, p.title, end)
            return true
        }
        val it = Item(ch.url, ch.name, p.start, end, p.title)
        save(ctx, list(ctx).filterNot { x -> x.url == it.url && x.start == it.start } + it)
        arm(ctx, it)
        return true
    }

    fun remove(ctx: Context, it: Item) {
        save(ctx, list(ctx).filterNot { x -> x.id == it.id })
        alarms(ctx).cancel(pending(ctx, it))
    }

    private fun alarms(ctx: Context) = ctx.getSystemService(Context.ALARM_SERVICE) as AlarmManager

    private fun pending(ctx: Context, it: Item): PendingIntent =
        PendingIntent.getBroadcast(ctx, it.id, Intent(ctx, SchedReceiver::class.java).setAction(ACTION).putExtra("id", it.id),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)

    /** Alarme exacte (même en veille) ; à défaut d'autorisation, alarme approchée. */
    private fun arm(ctx: Context, it: Item) {
        val at = (it.start - LEAD) * 1000
        val am = alarms(ctx)
        val pi = pending(ctx, it)
        val exact = Build.VERSION.SDK_INT < 31 || am.canScheduleExactAlarms()
        if (exact && Build.VERSION.SDK_INT >= 23) am.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, at, pi)
        else if (exact) am.setExact(AlarmManager.RTC_WAKEUP, at, pi)
        else if (Build.VERSION.SDK_INT >= 23) am.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, at, pi)
        else am.set(AlarmManager.RTC_WAKEUP, at, pi)
    }

    /**
     * Repose toutes les alarmes (démarrage de l'appli, redémarrage de l'appareil) ; démarre celles dont
     * l'heure est passée mais pas la fin ; retire et renvoie celles qui sont manquées.
     */
    fun rearm(ctx: Context): List<Item> {
        val now = nowEpoch()
        val missed = ArrayList<Item>()
        val keep = ArrayList<Item>()
        for (it in list(ctx)) {
            when {
                it.end <= now -> missed += it
                it.start - LEAD <= now -> fire(ctx, it, false)
                else -> { keep += it; arm(ctx, it) }
            }
        }
        save(ctx, keep)
        return missed
    }

    /** L'heure est venue : enregistrement lancé, programmation retirée. */
    fun fire(ctx: Context, it: Item, persist: Boolean = true) {
        if (persist) save(ctx, list(ctx).filterNot { x -> x.id == it.id })
        if (it.end > nowEpoch()) RecordService.start(ctx, Channel("", it.chName, it.url), it.title, it.end)
    }

    const val ACTION = "fr.popov.homerun.SCHED"
}

/** Alarme d'une programmation, ou redémarrage de l'appareil (alarmes reposées). */
class SchedReceiver : BroadcastReceiver() {
    override fun onReceive(ctx: Context, i: Intent) {
        when (i.action) {
            Sched.ACTION -> {
                val id = i.getIntExtra("id", 0)
                Sched.list(ctx).firstOrNull { it.id == id }?.let { Sched.fire(ctx, it) }
            }
            Intent.ACTION_BOOT_COMPLETED, "android.app.action.SCHEDULE_EXACT_ALARM_PERMISSION_STATE_CHANGED" -> {
                val missed = Sched.rearm(ctx)
                if (missed.isNotEmpty()) Prefs.get(ctx).sp.edit().putString("sched_missed",
                    missed.joinToString("\n") { "${it.chName} — ${it.title}" }).apply()
            }
        }
    }
}
