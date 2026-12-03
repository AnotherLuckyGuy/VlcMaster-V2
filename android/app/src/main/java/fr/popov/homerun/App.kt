package fr.popov.homerun

import android.app.Application
import android.app.NotificationChannel
import android.app.NotificationManager
import android.content.Context
import android.content.SharedPreferences
import android.os.Build
import androidx.preference.PreferenceManager
import org.videolan.libvlc.LibVLC

/**
 * HomeRun Player pour Android — lecteur TV pour tuners HDHomeRun (libVLC).
 *
 * Fichiers (équivalents des modules de la version Windows, src/) :
 *   App.kt              réglages, instance LibVLC partagée, canal de notifications
 *   Net.kt              requêtes HTTP + playlist M3U (Channel)
 *   Guide.kt            guide TV (api.hdhomerun.com)                ↔ guide_data.h
 *   MainActivity.kt     lecture, liste, zapping, PIP, HUD           ↔ vlcmaster.c, pip.h
 *   GuideActivity.kt    grille horaire (GuideGridView.kt)           ↔ guide_ui.h
 *   Tracks.kt           pistes audio et sous-titres                 ↔ tracks.h
 *   RecordService.kt    enregistrement (copie du flux en .ts)       ↔ record.h
 *   RecordingsActivity / RecPlayerActivity : liste et lecture des enregistrements
 *   TunerActivity.kt    infos tuner, firmware, scan des chaînes     ↔ tuner.h
 *   Updater.kt          nouvelle version sur GitHub                 ↔ update.h
 *   SettingsActivity.kt Paramètres ; textes en 6 langues dans res/values-xx
 */
class App : Application() {
    override fun onCreate() {
        super.onCreate()
        instance = this
        TimeFmt.refresh(this)
        // Format de l'heure : relu à chaque reprise d'un écran (réglage du système ou de Paramètres changé)
        registerActivityLifecycleCallbacks(object : ActivityLifecycleCallbacks {
            override fun onActivityResumed(a: android.app.Activity) = TimeFmt.refresh(a)
            override fun onActivityCreated(a: android.app.Activity, b: android.os.Bundle?) {}
            override fun onActivityStarted(a: android.app.Activity) {}
            override fun onActivityPaused(a: android.app.Activity) {}
            override fun onActivityStopped(a: android.app.Activity) {}
            override fun onActivitySaveInstanceState(a: android.app.Activity, b: android.os.Bundle) {}
            override fun onActivityDestroyed(a: android.app.Activity) {}
        })
        if (Build.VERSION.SDK_INT >= 26) {
            val nm = getSystemService(NotificationManager::class.java)
            nm.createNotificationChannel(
                NotificationChannel(CH_REC, getString(R.string.notif_channel_rec), NotificationManager.IMPORTANCE_LOW)
            )
        }
    }

    companion object {
        const val CH_REC = "rec"
        lateinit var instance: App
            private set
        fun instanceOrNull(): App? = if (::instance.isInitialized) instance else null

        private var vlc: LibVLC? = null
        private var vlcKey = ""

        /** Instance LibVLC partagée (options de Paramètres ; recréée si elles changent). */
        fun libVLC(ctx: Context): LibVLC {
            val p = Prefs.get(ctx)
            val opts = arrayListOf("--http-reconnect", "--no-stats", "--audio-time-stretch")
            if (BuildConfig.DEBUG) opts += "-v"
            val deint = p.deinterlace
            if (deint != "off") {
                opts += "--deinterlace=1"
                opts += "--deinterlace-mode=$deint"
            } else opts += "--deinterlace=0"
            val key = opts.joinToString(" ")
            val cur = vlc
            if (cur != null && vlcKey == key) return cur
            // Réglage changé : nouvelle instance.  L'ancienne n'est pas libérée ici (des
            // lecteurs peuvent encore l'utiliser) ; cela n'arrive qu'après un passage
            // dans Paramètres.
            val n = LibVLC(ctx.applicationContext, opts)
            vlc = n
            vlcKey = key
            return n
        }
    }
}

/** Réglages (SharedPreferences par défaut, partagées avec l'écran Paramètres). */
class Prefs(val sp: SharedPreferences) {
    // ---- 5 playlists mémorisées (↔ C.plUrl / plName / plEpg / plLast / plGroup de la version Windows).
    // La première garde les clés d'avant la 3.13 (playlist_url, last_channel, pl_group).
    /** Playlist active (0 à 4). */
    var plCur: Int
        get() = sp.getInt("pl_cur", 0).coerceIn(0, NPL - 1)
        set(v) = sp.edit().putInt("pl_cur", v.coerceIn(0, NPL - 1)).apply()
    private fun k(base0: String, base: String, i: Int) = if (i == 0) base0 else "${base}_$i"
    fun plUrl(i: Int): String = sp.getString(k("playlist_url", "pl_url", i), null)?.trim().orEmpty()
        .ifEmpty { if (i == 0 && !sp.contains("playlist_url")) DEFAULT_URL else "" }
    fun setPlUrl(i: Int, v: String) = sp.edit().putString(k("playlist_url", "pl_url", i), v.trim()).apply()
    fun plName(i: Int): String = sp.getString("pl_name_$i", "")!!.trim()
    fun setPlName(i: Int, v: String) = sp.edit().putString("pl_name_$i", v.trim()).apply()
    /** Guide XMLTV de la playlist i (adresse ou fichier ; vide = annoncé par la playlist, sinon HDHomeRun). */
    fun plEpg(i: Int): String = sp.getString("pl_epg_$i", "")!!.trim()
    fun setPlEpg(i: Int, v: String) = sp.edit().putString("pl_epg_$i", v.trim()).apply()
    /** Playlists remplies. */
    val plCount: Int get() = (0 until NPL).count { plUrl(it).isNotEmpty() }

    /** Libellé : « 2 · nom », à défaut l'hôte de son adresse, ou « (vide) ». */
    fun plLabel(i: Int, empty: String): String {
        val u = plUrl(i)
        val n = plName(i).ifEmpty {
            when {
                u.isEmpty() -> empty
                "://" in u -> u.substringAfter("://").takeWhile { it !in "/:?#" }
                else -> u.substringAfterLast('/')
            }
        }
        return "${i + 1} · $n"
    }

    var playlistUrl: String
        get() = plUrl(plCur).ifEmpty { if (plCur == 0) DEFAULT_URL else "" }
        set(v) = setPlUrl(plCur, v)
    val caching: Int get() = sp.getString("caching", "1000")!!.toIntOrNull() ?: 1000
    val hwDecoding: Boolean get() = sp.getBoolean("hw_decoding", true)
    val deinterlace: String get() = sp.getString("deinterlace", "yadif")!!
    val aspect: String get() = sp.getString("aspect", "")!!
    val resume: Boolean get() = sp.getBoolean("resume", true)
    /** Pause en différé (Timeshift.kt). */
    val timeshift: Boolean get() = sp.getBoolean("timeshift", false)
    /** Durée du HUD (s ; 0 = jamais au zapping, touche I seulement). */
    val hudSecs: Int get() = sp.getString("hud_secs", "5")!!.toIntOrNull() ?: 5
    /** Taille de l'encart PIP (% de la largeur de l'image, 15 à 50). */
    val pipPct: Int get() = (sp.getString("pip_size", "32")!!.toIntOrNull() ?: 32).coerceIn(15, 50)
    /** Synchro audio (ms, + = son retardé). */
    val audioDelay: Int get() = sp.getString("audio_delay", "0")!!.toIntOrNull() ?: 0
    val showGuide: Boolean get() = sp.getBoolean("show_guide", true)
    val recMargin: Int get() = sp.getString("rec_margin", "10")!!.toIntOrNull() ?: 10
    /** Format de l'heure : 0 = celui du système, 1 = 24 h, 2 = 12 h (TimeFmt). */
    val timeFmt: Int get() = (sp.getString("time_fmt", "0")!!.toIntOrNull() ?: 0).coerceIn(0, 2)
    /** Liens YouTube / Dailymotion / Twitch affichés dans la liste (masqués par défaut). */
    val showWeb: Boolean get() = sp.getBoolean("show_web", false)
    /** Groupe affiché de la playlist IPTV (« » = jamais choisi, « * » = toutes les chaînes). */
    var group: String
        get() = sp.getString(k("pl_group", "pl_group", plCur), "")!!
        set(v) = sp.edit().putString(k("pl_group", "pl_group", plCur), v).apply()
    val checkUpdates: Boolean get() = sp.getBoolean("check_updates", true)
    /** Dernière chaîne de la playlist active. */
    var lastChannel: String
        get() = sp.getString(k("last_channel", "pl_last", plCur), "")!!
        set(v) = sp.edit().putString(k("last_channel", "pl_last", plCur), v).apply()
    var volume: Int
        get() = sp.getInt("volume", 100)
        set(v) = sp.edit().putInt("volume", v).apply()
    /** Langue audio / sous-titres choisie (clé de Tracks.key ; « off » = sous-titres désactivés). */
    var audioPref: String
        get() = sp.getString("audio_pref", "")!!
        set(v) = sp.edit().putString("audio_pref", v).apply()
    var spuPref: String
        get() = sp.getString("spu_pref", "")!!
        set(v) = sp.edit().putString("spu_pref", v).apply()
    var skippedVersion: String
        get() = sp.getString("skipped_version", "")!!
        set(v) = sp.edit().putString("skipped_version", v).apply()

    /** Adresse du tuner (http://hôte[:port]) d'après la playlist. */
    val tunerBase: String get() = baseOf(playlistUrl)

    companion object {
        const val DEFAULT_URL = "http://192.168.1.90/lineup.m3u"
        const val NPL = 5
        fun get(ctx: Context) = Prefs(PreferenceManager.getDefaultSharedPreferences(ctx))
        fun baseOf(url: String): String {
            val m = Regex("^(https?://[^/]+)", RegexOption.IGNORE_CASE).find(url.trim())
            return m?.groupValues?.get(1) ?: "http://192.168.1.90"
        }
    }
}
