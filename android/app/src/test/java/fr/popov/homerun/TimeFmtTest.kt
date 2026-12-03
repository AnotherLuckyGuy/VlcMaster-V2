package fr.popov.homerun

import org.junit.Assert.assertEquals
import org.junit.Test
import java.util.Locale
import java.util.TimeZone

/** Format de l'heure et ordre jour / mois (↔ FmtTimeST, DmA / DmB de la version Windows). */
class TimeFmtTest {
    private val utc = TimeZone.getTimeZone("UTC")
    private val t2030 = 1796243400L          // 2026-12-02 20:30 UTC
    private val t0805 = 1796198700L          // 2026-12-02 08:05 UTC
    private val t0010 = 1796170200L          // 2026-12-02 00:10 UTC

    @Test fun h24() {
        assertEquals("20:30", TimeFmt.time(t2030, TimeFmt.H24, false, utc))
        assertEquals("08:05", TimeFmt.time(t0805, TimeFmt.H24, false, utc))
    }

    @Test fun h12() {
        assertEquals("8:30 PM", TimeFmt.time(t2030, TimeFmt.H12, true, utc, Locale.FRANCE))
        assertEquals("8:05 AM", TimeFmt.time(t0805, TimeFmt.H12, true, utc))
        assertEquals("12:10 AM", TimeFmt.time(t0010, TimeFmt.H12, true, utc))
    }

    @Test fun automatic() {
        assertEquals("20:30", TimeFmt.time(t2030, TimeFmt.AUTO, true, utc))
        assertEquals("8:30 PM", TimeFmt.time(t2030, TimeFmt.AUTO, false, utc, Locale.US))
    }

    @Test fun dayMonthOrder() {
        assertEquals("02/12", TimeFmt.dayMonth(t2030, false, utc))
        assertEquals("12/02", TimeFmt.dayMonth(t2030, true, utc))
    }
}
