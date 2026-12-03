package fr.popov.homerun

import android.content.Context
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.TimeZone

/**
 * Format des heures et des dates affichées (⚙ Paramètres › Interface › Format de l'heure).
 *   mode 0 = celui du système (réglage 12 / 24 h d'Android), 1 = 24 h (20:30), 2 = 12 h (8:30 PM).
 * Dates jour / mois dans l'ordre du système (mois d'abord aux États-Unis).
 *                                   (↔ FmtTimeST, MonthFirst, DmA / DmB de src/vlcmaster.c)
 */
object TimeFmt {
    const val AUTO = 0
    const val H24 = 1
    const val H12 = 2

    @Volatile var mode = AUTO
    @Volatile var system24 = true
    @Volatile var monthFirst = false

    /** Relit le réglage et ceux du système (appelé à chaque reprise d'un écran). */
    fun refresh(ctx: Context) {
        mode = Prefs.get(ctx).timeFmt
        system24 = android.text.format.DateFormat.is24HourFormat(ctx)
        monthFirst = runCatching {
            val p = android.text.format.DateFormat.getBestDateTimePattern(Locale.getDefault(), "dM")
            p.indexOf('M') in 0 until p.indexOf('d')
        }.getOrDefault(false)
    }

    /** Heure seule, selon le mode et le réglage du système. */
    fun time(t: Long, mode: Int = this.mode, sys24: Boolean = system24, tz: TimeZone = TimeZone.getDefault(),
             locale: Locale = Locale.getDefault()): String {
        val d = Date(t * 1000)
        val h24 = mode == H24 || (mode == AUTO && sys24)
        if (h24) return fmt("HH:mm", Locale.US, tz).format(d)
        // 12 h imposé : « 8:30 PM » comme sous Windows ; automatique : AM / PM de la langue
        return fmt("h:mm a", if (mode == H12) Locale.US else locale, tz).format(d)
    }

    /** Jour et mois : « 02/12 » (jour d'abord) ou « 12/02 » (mois d'abord). */
    fun dayMonth(t: Long, monthFirst: Boolean = this.monthFirst, tz: TimeZone = TimeZone.getDefault()): String =
        fmt(if (monthFirst) "MM/dd" else "dd/MM", Locale.US, tz).format(Date(t * 1000))

    /** « mer. 02/12 » : jour de la semaine abrégé, puis jour / mois. */
    fun dayLabel(t: Long, tz: TimeZone = TimeZone.getDefault(), locale: Locale = Locale.getDefault()): String =
        fmt("EEE", locale, tz).format(Date(t * 1000)) + " " + dayMonth(t, monthFirst, tz)

    /** Date et heure (liste des enregistrements) : « 02/12/2026  20:30 ». */
    fun dateTime(t: Long, tz: TimeZone = TimeZone.getDefault()): String =
        fmt(if (monthFirst) "MM/dd/yyyy" else "dd/MM/yyyy", Locale.US, tz).format(Date(t * 1000)) + "  " + time(t, tz = tz)

    private fun fmt(p: String, l: Locale, tz: TimeZone) = SimpleDateFormat(p, l).apply { timeZone = tz }
}
