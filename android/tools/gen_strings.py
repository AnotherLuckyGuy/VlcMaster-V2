#!/usr/bin/env python3
"""Génère app/src/main/res/values*/strings.xml (6 langues) à partir de la table ci-dessous.

Ordre des colonnes : fr, en, es, de, it, pt (comme src/lang_table.h de la version Windows,
dont les textes sont repris).  L'anglais va dans values/ (langue par défaut, comme sous
Windows quand la langue du système n'est pas l'une des six).

Usage : python tools/gen_strings.py   (depuis le dossier android/)
"""
import os

LANGS = ["fr", "en", "es", "de", "it", "pt"]

S = {
"app_name": ["HomeRun Player"] * 6,
"channels": ["Chaînes", "Channels", "Canales", "Sender", "Canali", "Canais"],
"btn_list": ["☰ Chaînes", "☰ Channels", "☰ Canales", "☰ Sender", "☰ Canali", "☰ Canais"],
"btn_prev": ["◀", "◀", "◀", "◀", "◀", "◀"],
"btn_next": ["▶", "▶", "▶", "▶", "▶", "▶"],
"btn_sound": ["🔊", "🔊", "🔊", "🔊", "🔊", "🔊"],
"btn_muted": ["🔇", "🔇", "🔇", "🔇", "🔇", "🔇"],
"btn_guide": ["Guide TV", "TV guide", "Guía de TV", "TV-Programm", "Guida TV", "Guia de TV"],
"btn_lang": ["♫ Langue", "♫ Language", "♫ Idioma", "♫ Sprache", "♫ Lingua", "♫ Idioma"],
"btn_rec": ["● Enreg.", "● Rec", "● Grabar", "● Aufn.", "● Reg.", "● Gravar"],
"btn_pip": ["PIP", "PiP", "PiP", "PiP", "PiP", "PiP"],
"btn_recs": ["Enregistrements", "Recordings", "Grabaciones", "Aufnahmen", "Registrazioni", "Gravações"],
"btn_full": ["⛶ Plein écran", "⛶ Full screen", "⛶ Pantalla completa", "⛶ Vollbild", "⛶ Schermo intero", "⛶ Ecrã inteiro"],
"btn_settings": ["⚙ Paramètres", "⚙ Settings", "⚙ Ajustes", "⚙ Einstellungen", "⚙ Impostazioni", "⚙ Definições"],
"btn_play": ["▶ Lecture", "▶ Play", "▶ Reproducir", "▶ Wiedergabe", "▶ Riproduci", "▶ Reproduzir"],
"btn_pause": ["❚❚ Pause", "❚❚ Pause", "❚❚ Pausa", "❚❚ Pause", "❚❚ Pausa", "❚❚ Pausa"],
"btn_back30": ["« 30 s", "« 30 s", "« 30 s", "« 30 s", "« 30 s", "« 30 s"],
"btn_fwd30": ["30 s »", "30 s »", "30 s »", "30 s »", "30 s »", "30 s »"],
"settings": ["Paramètres", "Settings", "Ajustes", "Einstellungen", "Impostazioni", "Definições"],

# ---- lecture, état
"opening": ["Ouverture de « %s »…", "Opening “%s”…", "Abriendo «%s»…", "„%s“ wird geöffnet…", "Apertura di «%s»…", "A abrir «%s»…"],
"loading_playlist": ["Chargement de la playlist…", "Loading the playlist…", "Cargando la lista…", "Playlist wird geladen…", "Caricamento della playlist…", "A carregar a lista…"],
"playlist_empty": ["La playlist ne contient aucune chaîne", "The playlist contains no channels", "La lista no contiene ningún canal", "Die Playlist enthält keine Sender", "La playlist non contiene canali", "A lista não contém canais"],
"playlist_error": ["%s\n\nVérifiez l'adresse de la playlist dans ⚙ Paramètres.", "%s\n\nCheck the playlist address in ⚙ Settings.", "%s\n\nCompruebe la dirección de la lista en ⚙ Ajustes.", "%s\n\nPrüfen Sie die Playlist-Adresse unter ⚙ Einstellungen.", "%s\n\nVerificate l'indirizzo della playlist in ⚙ Impostazioni.", "%s\n\nVerifique o endereço da lista em ⚙ Definições."],
"retrying": ["Flux interrompu — nouvelle tentative (%d)…", "Stream interrupted — retrying (%d)…", "Flujo interrumpido — reintentando (%d)…", "Stream unterbrochen — neuer Versuch (%d)…", "Flusso interrotto — nuovo tentativo (%d)…", "Fluxo interrompido — nova tentativa (%d)…"],
"cannot_play": ["Impossible de lire « %s ».\nTous les tuners sont peut-être occupés.", "Cannot play “%s”.\nAll tuners may be busy.", "No se puede reproducir «%s».\nQuizá todos los sintonizadores estén ocupados.", "„%s“ kann nicht wiedergegeben werden.\nMöglicherweise sind alle Tuner belegt.", "Impossibile riprodurre «%s».\nForse tutti i sintonizzatori sono occupati.", "Não é possível reproduzir «%s».\nTalvez todos os sintonizadores estejam ocupados."],
"volume_pct": ["Volume %d %%", "Volume %d %%", "Volumen %d %%", "Lautstärke %d %%", "Volume %d %%", "Volume %d %%"],
"muted": ["Son coupé", "Sound muted", "Sonido silenciado", "Ton aus", "Audio disattivato", "Som cortado"],
"unmuted": ["Son rétabli", "Sound restored", "Sonido restablecido", "Ton an", "Audio riattivato", "Som reposto"],
"next_prog": ["Ensuite %1$s  %2$s", "Next %1$s  %2$s", "Después %1$s  %2$s", "Danach %1$s  %2$s", "Dopo %1$s  %2$s", "A seguir %1$s  %2$s"],
"no_channel_num": ["Pas de chaîne %s", "No channel %s", "No hay canal %s", "Kein Sender %s", "Nessun canale %s", "Sem canal %s"],
"firmware_available": ["HDHomeRun : mise à jour du firmware disponible (%s)", "HDHomeRun: firmware update available (%s)", "HDHomeRun: actualización de firmware disponible (%s)", "HDHomeRun: Firmware-Update verfügbar (%s)", "HDHomeRun: aggiornamento firmware disponibile (%s)", "HDHomeRun: atualização de firmware disponível (%s)"],
"ctx_play": ["Regarder", "Watch", "Ver", "Ansehen", "Guarda", "Ver"],
"ctx_pip": ["Dans l'encart (PIP)", "In the inset (PiP)", "En el recuadro (PiP)", "Im Bild-im-Bild (PiP)", "Nel riquadro (PiP)", "No recorte (PiP)"],
"ctx_rec": ["Enregistrer…", "Record…", "Grabar…", "Aufnehmen…", "Registra…", "Gravar…"],

# ---- PIP
"pip_title": ["Image dans l'image (PIP)", "Picture-in-picture (PiP)", "Imagen en imagen (PiP)", "Bild im Bild (PiP)", "Picture-in-picture (PiP)", "Imagem na imagem (PiP)"],
"pip_choose": ["Chaîne de l'encart", "Inset channel", "Canal del recuadro", "Sender im Bild-im-Bild", "Canale del riquadro", "Canal do recorte"],
"pip_change": ["Changer de chaîne", "Change channel", "Cambiar de canal", "Sender wechseln", "Cambia canale", "Mudar de canal"],
"pip_swap": ["Inverser les images", "Swap pictures", "Intercambiar imágenes", "Bilder tauschen", "Inverti le immagini", "Trocar as imagens"],
"pip_sound_to_pip": ["Son de l'encart", "Sound from the inset", "Sonido del recuadro", "Ton vom Bild-im-Bild", "Audio del riquadro", "Som do recorte"],
"pip_sound_to_main": ["Son de l'image principale", "Sound from the main picture", "Sonido de la imagen principal", "Ton vom Hauptbild", "Audio dell'immagine principale", "Som da imagem principal"],
"pip_move": ["Déplacer l'encart", "Move the inset", "Mover el recuadro", "Bild-im-Bild verschieben", "Sposta il riquadro", "Mover o recorte"],
"pip_close": ["Fermer l'encart", "Close the inset", "Cerrar el recuadro", "Bild-im-Bild schließen", "Chiudi il riquadro", "Fechar o recorte"],
"pip_sound_pip": ["Son : encart", "Sound: inset", "Sonido: recuadro", "Ton: Bild-im-Bild", "Audio: riquadro", "Som: recorte"],
"pip_sound_main": ["Son : image principale", "Sound: main picture", "Sonido: imagen principal", "Ton: Hauptbild", "Audio: immagine principale", "Som: imagem principal"],

# ---- langues
"lang_title": ["Langue et sous-titres", "Language and subtitles", "Idioma y subtítulos", "Sprache und Untertitel", "Lingua e sottotitoli", "Idioma e legendas"],
"trk_audio_item": ["Langue audio : %s", "Audio language: %s", "Idioma de audio: %s", "Audiosprache: %s", "Lingua audio: %s", "Idioma do áudio: %s"],
"trk_spu_item": ["Sous-titres : %s", "Subtitles: %s", "Subtítulos: %s", "Untertitel: %s", "Sottotitoli: %s", "Legendas: %s"],
"trk_spu_off": ["Désactivés", "Off", "Desactivados", "Aus", "Disattivati", "Desativadas"],
"trk_none": ["Aucune piste audio ni sous-titres sur cette chaîne", "No audio tracks or subtitles on this channel", "Sin pistas de audio ni subtítulos en este canal", "Keine Tonspuren oder Untertitel auf diesem Sender", "Nessuna traccia audio né sottotitoli su questo canale", "Sem faixas de áudio nem legendas neste canal"],
"trk_qaa": ["Version originale", "Original version", "Versión original", "Originalfassung", "Versione originale", "Versão original"],
"trk_qad": ["Audiodescription", "Audio description", "Audiodescripción", "Audiodeskription", "Audiodescrizione", "Audiodescrição"],
"trk_qtz": ["Version multilingue", "Multilingual version", "Versión multilingüe", "Mehrsprachige Fassung", "Versione multilingue", "Versão multilingue"],
"trk_mis": ["Non codée", "Uncoded", "Sin codificar", "Nicht codiert", "Non codificata", "Não codificada"],
"trk_und": ["Indéterminée", "Undetermined", "Indeterminado", "Unbestimmt", "Indeterminata", "Indeterminado"],
"trk_ad": ["audiodescription", "audio description", "audiodescripción", "Audiodeskription", "audiodescrizione", "audiodescrição"],
"trk_hoh": ["malentendants", "hard of hearing", "personas con discapacidad auditiva", "Hörgeschädigte", "non udenti", "deficientes auditivos"],

# ---- guide
"guide_title": ["Guide TV", "TV guide", "Guía de TV", "TV-Programm", "Guida TV", "Guia de TV"],
"guide_loading": ["Guide TV : chargement…", "TV guide: loading…", "Guía de TV: cargando…", "TV-Programm: wird geladen…", "Guida TV: caricamento…", "Guia de TV: a carregar…"],
"guide_refresh": ["Actualiser", "Refresh", "Actualizar", "Aktualisieren", "Aggiorna", "Atualizar"],
"guide_watch": ["Regarder", "Watch", "Ver", "Ansehen", "Guarda", "Ver"],
"guide_record": ["Enregistrer", "Record", "Grabar", "Aufnehmen", "Registra", "Gravar"],
"guide_no_data": ["Pas de programme", "No programme", "Sin programa", "Kein Programm", "Nessun programma", "Sem programa"],
"guide_err_no_tuner": ["Guide TV indisponible : aucun HDHomeRun détecté (%s)", "TV guide unavailable: no HDHomeRun found (%s)", "Guía de TV no disponible: no se ha detectado ningún HDHomeRun (%s)", "TV-Programm nicht verfügbar: kein HDHomeRun gefunden (%s)", "Guida TV non disponibile: nessun HDHomeRun rilevato (%s)", "Guia de TV indisponível: nenhum HDHomeRun detetado (%s)"],
"guide_err_service": ["Guide TV indisponible : %s", "TV guide unavailable: %s", "Guía de TV no disponible: %s", "TV-Programm nicht verfügbar: %s", "Guida TV non disponibile: %s", "Guia de TV indisponível: %s"],
"guide_err_empty": ["Guide TV indisponible : le service guide n'a renvoyé aucun programme", "TV guide unavailable: the guide service returned no programmes", "Guía de TV no disponible: el servicio no devolvió ningún programa", "TV-Programm nicht verfügbar: der Dienst hat keine Sendungen geliefert", "Guida TV non disponibile: il servizio non ha restituito programmi", "Guia de TV indisponível: o serviço não devolveu programas"],

# ---- enregistrement
"recordings": ["Enregistrements", "Recordings", "Grabaciones", "Aufnahmen", "Registrazioni", "Gravações"],
"rec_title": ["Enregistrer %s", "Record %s", "Grabar %s", "%s aufnehmen", "Registra %s", "Gravar %s"],
"rec_until_end": ["Jusqu'à la fin de « %1$s » (%2$s)", "Until the end of “%1$s” (%2$s)", "Hasta el final de «%1$s» (%2$s)", "Bis zum Ende von „%1$s“ (%2$s)", "Fino alla fine di «%1$s» (%2$s)", "Até ao fim de «%1$s» (%2$s)"],
"rec_for": ["Enregistrer %s", "Record %s", "Grabar %s", "%s aufnehmen", "Registra %s", "Gravar %s"],
"rec_unlimited": ["Enregistrer sans limite", "Record without limit", "Grabar sin límite", "Ohne Begrenzung aufnehmen", "Registra senza limite", "Gravar sem limite"],
"rec_stop_one": ["Arrêter l'enregistrement de %s", "Stop recording %s", "Detener la grabación de %s", "Aufnahme von %s stoppen", "Ferma la registrazione di %s", "Parar a gravação de %s"],
"rec_started": ["● Enregistrement de %s (sans limite)", "● Recording %s (no limit)", "● Grabando %s (sin límite)", "● Aufnahme von %s (ohne Begrenzung)", "● Registrazione di %s (senza limite)", "● A gravar %s (sem limite)"],
"rec_started_until": ["● Enregistrement de %1$s jusqu'à %2$s", "● Recording %1$s until %2$s", "● Grabando %1$s hasta las %2$s", "● Aufnahme von %1$s bis %2$s", "● Registrazione di %1$s fino alle %2$s", "● A gravar %1$s até às %2$s"],
"rec_done": ["Enregistrement de %1$s terminé · %2$s · %3$s", "Recording of %1$s finished · %2$s · %3$s", "Grabación de %1$s terminada · %2$s · %3$s", "Aufnahme von %1$s beendet · %2$s · %3$s", "Registrazione di %1$s terminata · %2$s · %3$s", "Gravação de %1$s terminada · %2$s · %3$s"],
"rec_stopped_err": ["Enregistrement de %1$s arrêté (%2$s) · %3$s · %4$s", "Recording of %1$s stopped (%2$s) · %3$s · %4$s", "Grabación de %1$s detenida (%2$s) · %3$s · %4$s", "Aufnahme von %1$s abgebrochen (%2$s) · %3$s · %4$s", "Registrazione di %1$s interrotta (%2$s) · %3$s · %4$s", "Gravação de %1$s parada (%2$s) · %3$s · %4$s"],
"rec_failed": ["Enregistrement de %1$s impossible : %2$s", "Cannot record %1$s: %2$s", "No se puede grabar %1$s: %2$s", "Aufnahme von %1$s nicht möglich: %2$s", "Impossibile registrare %1$s: %2$s", "Não é possível gravar %1$s: %2$s"],
"rec_no_data": ["aucune donnée reçue", "no data received", "no se recibieron datos", "keine Daten empfangen", "nessun dato ricevuto", "nenhum dado recebido"],
"rec_err_no_tuner": ["aucun tuner libre", "no tuner available", "ningún sintonizador libre", "kein Tuner frei", "nessun sintonizzatore libero", "nenhum sintonizador livre"],
"rec_until": ["jusqu'à %s", "until %s", "hasta las %s", "bis %s", "fino alle %s", "até às %s"],
"rec_no_limit": ["sans limite", "no limit", "sin límite", "ohne Begrenzung", "senza limite", "sem limite"],
"rec_starting": ["Démarrage…", "Starting…", "Iniciando…", "Wird gestartet…", "Avvio…", "A iniciar…"],
"rec_stop_all": ["Tout arrêter", "Stop all", "Detener todo", "Alle stoppen", "Ferma tutto", "Parar tudo"],
"rec_stop": ["Arrêter", "Stop", "Detener", "Stoppen", "Ferma", "Parar"],
"rec_stop_confirm": ["Arrêter cet enregistrement ?", "Stop this recording?", "¿Detener esta grabación?", "Diese Aufnahme stoppen?", "Fermare questa registrazione?", "Parar esta gravação?"],
"rec_indicator": ["● ENR", "● REC", "● GRAB", "● AUFN", "● REG", "● GRAV"],
"rec_live_line": ["En cours · %1$s · %2$s", "Recording · %1$s · %2$s", "Grabando · %1$s · %2$s", "Läuft · %1$s · %2$s", "In corso · %1$s · %2$s", "A gravar · %1$s · %2$s"],
"rec_resume_at": ["reprise à %s", "resume at %s", "continuar en %s", "fortsetzen bei %s", "riprendi da %s", "retomar em %s"],
"rec_play": ["Lire", "Play", "Reproducir", "Abspielen", "Riproduci", "Reproduzir"],
"rec_play_start": ["Lire depuis le début", "Play from the start", "Reproducir desde el principio", "Von Anfang an abspielen", "Riproduci dall'inizio", "Reproduzir desde o início"],
"rec_empty": ["Aucun enregistrement", "No recordings", "Ninguna grabación", "Keine Aufnahmen", "Nessuna registrazione", "Nenhuma gravação"],
"rec_folder": ["Dossier : %s", "Folder: %s", "Carpeta: %s", "Ordner: %s", "Cartella: %s", "Pasta: %s"],
"rec_delete_title": ["Supprimer", "Delete", "Eliminar", "Löschen", "Elimina", "Eliminar"],
"rec_delete_msg": ["Supprimer « %s » ?\n\nLe fichier sera définitivement effacé.", "Delete “%s”?\n\nThe file will be permanently erased.", "¿Eliminar «%s»?\n\nEl archivo se borrará definitivamente.", "„%s“ löschen?\n\nDie Datei wird endgültig gelöscht.", "Eliminare «%s»?\n\nIl file sarà cancellato definitivamente.", "Eliminar «%s»?\n\nO ficheiro será apagado definitivamente."],
"delete": ["Supprimer", "Delete", "Eliminar", "Löschen", "Elimina", "Eliminar"],
"notif_channel_rec": ["Enregistrements", "Recordings", "Grabaciones", "Aufnahmen", "Registrazioni", "Gravações"],

# ---- tuner
"tuner_title": ["Tuner HDHomeRun", "HDHomeRun tuner", "Sintonizador HDHomeRun", "HDHomeRun-Tuner", "Sintonizzatore HDHomeRun", "Sintonizador HDHomeRun"],
"tuner_loading": ["Lecture de %s…", "Reading %s…", "Leyendo %s…", "%s wird gelesen…", "Lettura di %s…", "A ler %s…"],
"tuner_unreachable": ["HDHomeRun injoignable (%1$s) : %2$s", "HDHomeRun unreachable (%1$s): %2$s", "HDHomeRun inaccesible (%1$s): %2$s", "HDHomeRun nicht erreichbar (%1$s): %2$s", "HDHomeRun irraggiungibile (%1$s): %2$s", "HDHomeRun inacessível (%1$s): %2$s"],
"tuner_name": ["Nom", "Name", "Nombre", "Name", "Nome", "Nome"],
"tuner_model": ["Modèle", "Model", "Modelo", "Modell", "Modello", "Modelo"],
"tuner_id": ["Identifiant", "Device ID", "Identificador", "Geräte-ID", "Identificativo", "Identificador"],
"tuner_count": ["Tuners", "Tuners", "Sintonizadores", "Tuner", "Sintonizzatori", "Sintonizadores"],
"tuner_fw": ["Firmware", "Firmware", "Firmware", "Firmware", "Firmware", "Firmware"],
"tuner_upgrade": ["Mise à jour du firmware disponible : %s\nElle s'installe depuis la page du tuner ou l'appli HDHomeRun.", "Firmware update available: %s\nInstall it from the tuner's page or the HDHomeRun app.", "Actualización de firmware disponible: %s\nSe instala desde la página del sintonizador o la app HDHomeRun.", "Firmware-Update verfügbar: %s\nInstallation über die Seite des Tuners oder die HDHomeRun-App.", "Aggiornamento firmware disponibile: %s\nSi installa dalla pagina del sintonizzatore o dall'app HDHomeRun.", "Atualização de firmware disponível: %s\nInstala-se a partir da página do sintonizador ou da app HDHomeRun."],
"tuner_up_to_date": ["Firmware à jour", "Firmware up to date", "Firmware actualizado", "Firmware aktuell", "Firmware aggiornato", "Firmware atualizado"],
"tuner_refresh": ["Actualiser", "Refresh", "Actualizar", "Aktualisieren", "Aggiorna", "Atualizar"],
"tuner_web": ["Page du tuner", "Tuner page", "Página del sintonizador", "Tuner-Seite", "Pagina del sintonizzatore", "Página do sintonizador"],
"scan_title": ["Scan des chaînes", "Channel scan", "Búsqueda de canales", "Sendersuchlauf", "Ricerca canali", "Procura de canais"],
"scan_help": ["Recherche toutes les chaînes reçues par l'antenne. Pendant le scan, le tuner ne peut rien diffuser ; la liste des chaînes est remplacée à la fin.", "Searches for all channels received by the antenna. The tuner cannot stream during the scan; the channel list is replaced at the end.", "Busca todos los canales recibidos por la antena. Durante la búsqueda el sintonizador no puede emitir; la lista se sustituye al final.", "Sucht alle über die Antenne empfangenen Sender. Während des Suchlaufs kann der Tuner nichts streamen; die Senderliste wird am Ende ersetzt.", "Cerca tutti i canali ricevuti dall'antenna. Durante la ricerca il sintonizzatore non può trasmettere; l'elenco viene sostituito alla fine.", "Procura todos os canais recebidos pela antena. Durante a procura o sintonizador não pode transmitir; a lista é substituída no fim."],
"scan_confirm": ["Lancer un scan des chaînes ? La lecture en cours et les enregistrements seront interrompus.", "Start a channel scan? Current playback and recordings will be interrupted.", "¿Iniciar una búsqueda de canales? Se interrumpirán la reproducción y las grabaciones.", "Sendersuchlauf starten? Wiedergabe und Aufnahmen werden unterbrochen.", "Avviare una ricerca canali? La riproduzione e le registrazioni saranno interrotte.", "Iniciar uma procura de canais? A reprodução e as gravações serão interrompidas."],
"scan_start": ["Lancer le scan", "Start scan", "Iniciar búsqueda", "Suchlauf starten", "Avvia ricerca", "Iniciar procura"],
"scan_abort": ["Arrêter le scan", "Stop scan", "Detener búsqueda", "Suchlauf abbrechen", "Interrompi ricerca", "Parar procura"],
"scan_progress": ["Scan : %1$d %% · %2$d chaînes trouvées", "Scan: %1$d %% · %2$d channels found", "Búsqueda: %1$d %% · %2$d canales encontrados", "Suchlauf: %1$d %% · %2$d Sender gefunden", "Ricerca: %1$d %% · %2$d canali trovati", "Procura: %1$d %% · %2$d canais encontrados"],
"scan_done": ["Scan terminé. La liste des chaînes sera rechargée.", "Scan finished. The channel list will be reloaded.", "Búsqueda terminada. La lista de canales se recargará.", "Suchlauf beendet. Die Senderliste wird neu geladen.", "Ricerca terminata. L'elenco dei canali sarà ricaricato.", "Procura terminada. A lista de canais será recarregada."],
"scan_failed": ["Le scan n'a pas pu démarrer : %s", "The scan could not start: %s", "No se pudo iniciar la búsqueda: %s", "Suchlauf konnte nicht starten: %s", "Impossibile avviare la ricerca: %s", "Não foi possível iniciar a procura: %s"],

# ---- mises à jour
"update_banner": ["Nouvelle version %s disponible — toucher pour télécharger (appui long : ignorer)", "New version %s available — tap to download (long press: ignore)", "Nueva versión %s disponible — toque para descargar (pulsación larga: ignorar)", "Neue Version %s verfügbar — tippen zum Herunterladen (lange drücken: ignorieren)", "Nuova versione %s disponibile — tocca per scaricare (pressione lunga: ignora)", "Nova versão %s disponível — toque para transferir (toque longo: ignorar)"],
"update_checking": ["Vérification…", "Checking…", "Comprobando…", "Wird geprüft…", "Verifica…", "A verificar…"],
"update_none": ["Version %1$s à jour (dernière : %2$s)", "Version %1$s is up to date (latest: %2$s)", "Versión %1$s actualizada (última: %2$s)", "Version %1$s ist aktuell (neueste: %2$s)", "Versione %1$s aggiornata (ultima: %2$s)", "Versão %1$s atualizada (última: %2$s)"],
"update_failed": ["Vérification impossible : %s", "Check failed: %s", "No se pudo comprobar: %s", "Prüfung fehlgeschlagen: %s", "Verifica non riuscita: %s", "Não foi possível verificar: %s"],
"version_current": ["Version %s", "Version %s", "Versión %s", "Version %s", "Versione %s", "Versão %s"],

# ---- paramètres
"set_cat_play": ["Lecture", "Playback", "Reproducción", "Wiedergabe", "Riproduzione", "Reprodução"],
"set_cat_guide": ["Guide TV et enregistrement", "TV guide and recording", "Guía de TV y grabación", "TV-Programm und Aufnahme", "Guida TV e registrazione", "Guia de TV e gravação"],
"set_cat_ui": ["Interface", "Interface", "Interfaz", "Oberfläche", "Interfaccia", "Interface"],
"set_cat_tuner": ["HDHomeRun et mises à jour", "HDHomeRun and updates", "HDHomeRun y actualizaciones", "HDHomeRun und Updates", "HDHomeRun e aggiornamenti", "HDHomeRun e atualizações"],
"set_playlist": ["Adresse de la playlist (lineup.m3u)", "Playlist address (lineup.m3u)", "Dirección de la lista (lineup.m3u)", "Playlist-Adresse (lineup.m3u)", "Indirizzo della playlist (lineup.m3u)", "Endereço da lista (lineup.m3u)"],
"set_playlist_help": ["Exemple : http://192.168.1.90/lineup.m3u", "Example: http://192.168.1.90/lineup.m3u", "Ejemplo: http://192.168.1.90/lineup.m3u", "Beispiel: http://192.168.1.90/lineup.m3u", "Esempio: http://192.168.1.90/lineup.m3u", "Exemplo: http://192.168.1.90/lineup.m3u"],
"set_resume": ["Reprendre la dernière chaîne au démarrage", "Resume the last channel at startup", "Reanudar el último canal al iniciar", "Beim Start den letzten Sender fortsetzen", "Riprendi l'ultimo canale all'avvio", "Retomar o último canal ao iniciar"],
"set_cache": ["Mémoire tampon réseau", "Network cache", "Caché de red", "Netzwerkpuffer", "Cache di rete", "Cache de rede"],
"set_hw": ["Décodage matériel", "Hardware decoding", "Decodificación por hardware", "Hardware-Dekodierung", "Decodifica hardware", "Descodificação por hardware"],
"set_hw_help": ["Désactivez-le si l'image est verte ou saccadée", "Turn it off if the picture is green or choppy", "Desactívela si la imagen se ve verde o a saltos", "Deaktivieren, wenn das Bild grün ist oder ruckelt", "Disattivatela se l'immagine è verde o scattosa", "Desative-a se a imagem estiver verde ou aos saltos"],
"set_deint": ["Désentrelacement", "Deinterlacing", "Desentrelazado", "Deinterlacing", "Deinterlacciamento", "Desentrelaçamento"],
"set_aspect": ["Format d'image", "Aspect ratio", "Relación de aspecto", "Seitenverhältnis", "Formato immagine", "Proporção da imagem"],
"set_guide": ["Guide TV", "TV guide", "Guía de TV", "TV-Programm", "Guida TV", "Guia de TV"],
"set_guide_help": ["Programme en cours sous chaque chaîne (service guide de SiliconDust)", "Current programme under each channel (SiliconDust guide service)", "Programa actual bajo cada canal (servicio de guía de SiliconDust)", "Aktuelle Sendung unter jedem Sender (Programmdienst von SiliconDust)", "Programma in corso sotto ogni canale (servizio guida di SiliconDust)", "Programa atual sob cada canal (serviço de guia da SiliconDust)"],
"set_margin": ["Marge après la fin de l'émission", "Margin after the end of the programme", "Margen tras el final del programa", "Puffer nach Sendungsende", "Margine dopo la fine del programma", "Margem após o fim do programa"],
"set_lang": ["Langue / Language", "Language", "Idioma", "Sprache", "Lingua", "Idioma"],
"set_timefmt": ["Format de l'heure", "Time format", "Formato de hora", "Zeitformat", "Formato dell'ora", "Formato da hora"],
"set_tuner_help": ["Modèle, firmware, scan des chaînes", "Model, firmware, channel scan", "Modelo, firmware, búsqueda de canales", "Modell, Firmware, Sendersuchlauf", "Modello, firmware, ricerca canali", "Modelo, firmware, procura de canais"],
"set_updchk": ["Signaler les nouvelles versions", "Report new versions", "Avisar de nuevas versiones", "Neue Versionen melden", "Segnala nuove versioni", "Avisar de novas versões"],
"set_updnow": ["Vérifier maintenant", "Check now", "Comprobar ahora", "Jetzt prüfen", "Verifica ora", "Verificar agora"],

# ---- son AC-4 (ATSC 3.0)
"set_ac4": ["Son des chaînes ATSC 3.0 (AC-4, États-Unis) : conversion par ffmpeg", "ATSC 3.0 channel sound (AC-4, United States): conversion by ffmpeg", "Sonido de los canales ATSC 3.0 (AC-4, Estados Unidos): conversión con ffmpeg", "Ton der ATSC-3.0-Sender (AC-4, USA): Umwandlung mit ffmpeg", "Audio dei canali ATSC 3.0 (AC-4, Stati Uniti): conversione con ffmpeg", "Som dos canais ATSC 3.0 (AC-4, Estados Unidos): conversão com ffmpeg"],
"set_ac4_help": ["VLC ne décode pas le son Dolby AC-4 (chaînes muettes). ffmpeg, inclus dans l'appli, le convertit en AC-3 sur les chaînes concernées.", "VLC cannot decode Dolby AC-4 sound (silent channels). ffmpeg, included in the app, converts it to AC-3 on those channels.", "VLC no decodifica el sonido Dolby AC-4 (canales mudos). ffmpeg, incluido en la aplicación, lo convierte a AC-3 en esos canales.", "VLC kann Dolby-AC-4-Ton nicht dekodieren (stumme Sender). Das in der App enthaltene ffmpeg wandelt ihn bei diesen Sendern in AC-3 um.", "VLC non decodifica l'audio Dolby AC-4 (canali muti). ffmpeg, incluso nell'app, lo converte in AC-3 su quei canali.", "O VLC não descodifica o som Dolby AC-4 (canais sem som). O ffmpeg, incluído na aplicação, converte-o em AC-3 nesses canais."],
"set_ac4_nobin": ["ffmpeg n'est pas inclus dans cette version de l'appli (compilation locale) : utilisez l'APK des releases GitHub.", "ffmpeg is not included in this build of the app (local build): use the APK from the GitHub releases.", "ffmpeg no está incluido en esta versión de la aplicación (compilación local): use el APK de las versiones de GitHub.", "ffmpeg ist in diesem Build der App nicht enthalten (lokaler Build): verwenden Sie das APK aus den GitHub-Releases.", "ffmpeg non è incluso in questa versione dell'app (compilazione locale): usate l'APK delle release GitHub.", "O ffmpeg não está incluído nesta versão da aplicação (compilação local): use o APK das versões do GitHub."],
"set_ac4_license": ["ffmpeg : licence et source", "ffmpeg: licence and source", "ffmpeg: licencia y código fuente", "ffmpeg: Lizenz und Quellcode", "ffmpeg: licenza e sorgente", "ffmpeg: licença e código-fonte"],
"set_ac4_license_help": ["librempeg, licence AGPL v3", "librempeg, AGPL v3 licence", "librempeg, licencia AGPL v3", "librempeg, AGPL-v3-Lizenz", "librempeg, licenza AGPL v3", "librempeg, licença AGPL v3"],
"ac4_show_license": ["Licence", "Licence", "Licencia", "Lizenz", "Licenza", "Licença"],
"ac4_converting": ["Son AC-4 : conversion par ffmpeg…", "AC-4 sound: converting with ffmpeg…", "Sonido AC-4: conversión con ffmpeg…", "AC-4-Ton: Umwandlung mit ffmpeg…", "Audio AC-4: conversione con ffmpeg…", "Som AC-4: conversão com ffmpeg…"],
"ac4_unreadable": ["Son AC-4 (ATSC 3.0) illisible par VLC : voir ⚙ Paramètres", "AC-4 sound (ATSC 3.0) cannot be played by VLC: see ⚙ Settings", "Sonido AC-4 (ATSC 3.0) ilegible para VLC: vea ⚙ Ajustes", "AC-4-Ton (ATSC 3.0) kann VLC nicht abspielen: siehe ⚙ Einstellungen", "Audio AC-4 (ATSC 3.0) illeggibile da VLC: vedere ⚙ Impostazioni", "Som AC-4 (ATSC 3.0) ilegível pelo VLC: ver ⚙ Definições"],
"ac4_unreadable_nobin": ["Son AC-4 (ATSC 3.0) illisible par VLC : installez l'APK des releases GitHub (avec ffmpeg)", "AC-4 sound (ATSC 3.0) cannot be played by VLC: install the APK from the GitHub releases (with ffmpeg)", "Sonido AC-4 (ATSC 3.0) ilegible para VLC: instale el APK de las versiones de GitHub (con ffmpeg)", "AC-4-Ton (ATSC 3.0) kann VLC nicht abspielen: installieren Sie das APK aus den GitHub-Releases (mit ffmpeg)", "Audio AC-4 (ATSC 3.0) illeggibile da VLC: installate l'APK delle release GitHub (con ffmpeg)", "Som AC-4 (ATSC 3.0) ilegível pelo VLC: instale o APK das versões do GitHub (com ffmpeg)"],

# ---- détection du HDHomeRun (Discover.kt, ↔ src/discover.h)
"disc_detect": ["Détecter le HDHomeRun", "Detect HDHomeRun", "Detectar el HDHomeRun", "HDHomeRun suchen", "Rileva l'HDHomeRun", "Detetar o HDHomeRun"],
"disc_detect_help": ["Cherche les tuners HDHomeRun du réseau local et règle l'adresse de la playlist", "Looks for HDHomeRun tuners on the local network and sets the playlist address", "Busca los sintonizadores HDHomeRun de la red local y ajusta la dirección de la lista", "Sucht HDHomeRun-Tuner im lokalen Netzwerk und stellt die Playlist-Adresse ein", "Cerca i sintonizzatori HDHomeRun della rete locale e imposta l'indirizzo della playlist", "Procura os sintonizadores HDHomeRun da rede local e define o endereço da lista"],
"disc_searching": ["Recherche des HDHomeRun sur le réseau local…", "Looking for HDHomeRun tuners on the local network…", "Buscando HDHomeRun en la red local…", "Suche nach HDHomeRun im lokalen Netzwerk…", "Ricerca degli HDHomeRun sulla rete locale…", "A procurar HDHomeRun na rede local…"],
"disc_found": ["HDHomeRun trouvé : %1$s (%2$s)", "HDHomeRun found: %1$s (%2$s)", "HDHomeRun encontrado: %1$s (%2$s)", "HDHomeRun gefunden: %1$s (%2$s)", "HDHomeRun trovato: %1$s (%2$s)", "HDHomeRun encontrado: %1$s (%2$s)"],
"disc_choose": ["Plusieurs HDHomeRun trouvés", "Several HDHomeRun tuners found", "Se encontraron varios HDHomeRun", "Mehrere HDHomeRun gefunden", "Trovati diversi HDHomeRun", "Vários HDHomeRun encontrados"],
"disc_none": ["Aucun HDHomeRun trouvé sur le réseau local.\n\nVérifiez que le tuner est allumé et que l'appareil est connecté au même réseau (Wi-Fi ou Ethernet) que lui, puis réessayez ou saisissez l'adresse de la playlist.", "No HDHomeRun found on the local network.\n\nCheck that the tuner is on and that this device is connected to the same network (Wi-Fi or Ethernet), then try again or enter the playlist address.", "No se encontró ningún HDHomeRun en la red local.\n\nCompruebe que el sintonizador está encendido y que este dispositivo está conectado a la misma red (Wi-Fi o Ethernet), y vuelva a intentarlo o introduzca la dirección de la lista.", "Kein HDHomeRun im lokalen Netzwerk gefunden.\n\nPrüfen Sie, ob der Tuner eingeschaltet und dieses Gerät mit demselben Netzwerk (WLAN oder Ethernet) verbunden ist, und versuchen Sie es erneut oder geben Sie die Playlist-Adresse ein.", "Nessun HDHomeRun trovato sulla rete locale.\n\nVerificate che il sintonizzatore sia acceso e che questo dispositivo sia collegato alla stessa rete (Wi-Fi o Ethernet), poi riprovate o inserite l'indirizzo della playlist.", "Nenhum HDHomeRun encontrado na rede local.\n\nVerifique se o sintonizador está ligado e se este dispositivo está na mesma rede (Wi-Fi ou Ethernet), e tente novamente ou introduza o endereço da lista."],

# ---- playlists IPTV (groupes, liens web)
"grp_all": ["Toutes les chaînes (%d)", "All channels (%d)", "Todos los canales (%d)", "Alle Sender (%d)", "Tutti i canali (%d)", "Todos os canais (%d)"],
"grp_none": ["Sans groupe", "No group", "Sin grupo", "Ohne Gruppe", "Senza gruppo", "Sem grupo"],
"set_showweb": ["Afficher les liens YouTube, Dailymotion et Twitch (souvent illisibles)", "Show YouTube, Dailymotion and Twitch links (often unplayable)", "Mostrar los enlaces de YouTube, Dailymotion y Twitch (a menudo ilegibles)", "YouTube-, Dailymotion- und Twitch-Links anzeigen (oft nicht abspielbar)", "Mostra i link YouTube, Dailymotion e Twitch (spesso illeggibili)", "Mostrar as ligações YouTube, Dailymotion e Twitch (muitas vezes ilegíveis)"],
"iptv_dead": ["Cette chaîne ne répond pas : son flux est peut-être arrêté ou réservé à un autre pays.\nChoisissez une autre chaîne.", "This channel is not responding: its stream may be down or limited to another country.\nChoose another channel.", "Este canal no responde: su emisión puede estar caída o limitada a otro país.\nElija otro canal.", "Dieser Sender antwortet nicht: Sein Stream ist vielleicht abgeschaltet oder auf ein anderes Land beschränkt.\nWählen Sie einen anderen Sender.", "Questo canale non risponde: il suo flusso potrebbe essere spento o riservato a un altro paese.\nScegliete un altro canale.", "Este canal não responde: a sua emissão pode estar parada ou reservada a outro país.\nEscolha outro canal."],

# ---- 5 playlists mémorisées, guide XMLTV
"pl_empty": ["(vide)", "(empty)", "(vacía)", "(leer)", "(vuota)", "(vazia)"],
"set_pl": ["Playlist", "Playlist", "Lista", "Playlist", "Playlist", "Lista"],
"set_pl_name": ["Nom", "Name", "Nombre", "Name", "Nome", "Nome"],
"set_pl_epg": ["Guide TV XMLTV de cette playlist", "XMLTV TV guide for this playlist", "Guía XMLTV de esta lista", "XMLTV-Programm für diese Playlist", "Guida XMLTV di questa playlist", "Guia XMLTV desta lista"],
"set_pl_epg_help": ["Adresse d'un fichier .xml, .xml.gz ou .zip. Vide = guide annoncé par la playlist, sinon guide du HDHomeRun.", "Address of an .xml, .xml.gz or .zip file. Empty = guide announced by the playlist, otherwise the HDHomeRun guide.", "Dirección de un archivo .xml, .xml.gz o .zip. Vacío = guía anunciada por la lista, si no guía del HDHomeRun.", "Adresse einer .xml-, .xml.gz- oder .zip-Datei. Leer = von der Playlist angegebenes Programm, sonst HDHomeRun-Programm.", "Indirizzo di un file .xml, .xml.gz o .zip. Vuoto = guida indicata dalla playlist, altrimenti guida dell'HDHomeRun.", "Endereço de um ficheiro .xml, .xml.gz ou .zip. Vazio = guia anunciado pela lista, senão guia do HDHomeRun."],
"set_pl_epg_auto": ["Automatique (guide annoncé par la playlist, sinon HDHomeRun)", "Automatic (guide announced by the playlist, otherwise HDHomeRun)", "Automático (guía anunciada por la lista, si no HDHomeRun)", "Automatisch (von der Playlist angegeben, sonst HDHomeRun)", "Automatico (guida indicata dalla playlist, altrimenti HDHomeRun)", "Automático (guia anunciado pela lista, senão HDHomeRun)"],
"set_pl_epg_file": ["Choisir un guide TV XMLTV", "Choose an XMLTV TV guide", "Elegir una guía XMLTV", "XMLTV-Programm auswählen", "Scegli una guida XMLTV", "Escolher um guia XMLTV"],
"xmltv_linked": ["Guide XMLTV : %d chaînes de la liste reliées", "XMLTV guide: %d channels of the list matched", "Guía XMLTV: %d canales de la lista enlazados", "XMLTV-Programm: %d Sender der Liste zugeordnet", "Guida XMLTV: %d canali della lista collegati", "Guia XMLTV: %d canais da lista ligados"],
"xmltv_err_empty_zip": ["guide XMLTV : archive vide", "XMLTV guide: empty archive", "guía XMLTV: archivo vacío", "XMLTV-Programm: Archiv leer", "guida XMLTV: archivio vuoto", "guia XMLTV: arquivo vazio"],
"xmltv_err_not": ["ce fichier n'est pas un guide XMLTV", "this file is not an XMLTV guide", "este archivo no es una guía XMLTV", "diese Datei ist kein XMLTV-Programm", "questo file non è una guida XMLTV", "este ficheiro não é um guia XMLTV"],
"xmltv_err_none": ["Guide TV indisponible : le guide XMLTV ne contient aucun programme pour les prochains jours", "TV guide unavailable: the XMLTV guide has no programmes for the coming days", "Guía de TV no disponible: la guía XMLTV no contiene programas para los próximos días", "TV-Programm nicht verfügbar: das XMLTV-Programm enthält keine Sendungen für die nächsten Tage", "Guida TV non disponibile: la guida XMLTV non contiene programmi per i prossimi giorni", "Guia de TV indisponível: o guia XMLTV não contém programas para os próximos dias"],

# ---- pause en différé (Timeshift.kt)
"set_timeshift": ["Pause en différé : la pause garde le direct en mémoire (30 min au plus)", "Time-shift pause: pausing keeps the live stream in memory (up to 30 min)", "Pausa en diferido: la pausa guarda el directo en memoria (30 min como máximo)", "Zeitversetzte Pause: Die Pause speichert das Live-Bild (höchstens 30 min)", "Pausa in differita: la pausa tiene in memoria la diretta (30 min al massimo)", "Pausa em diferido: a pausa guarda o direto em memória (30 min no máximo)"],
"set_timeshift_help": ["À la reprise, l'émission continue là où vous l'aviez arrêtée. Un compteur indique le retard sur le direct ; touchez-le (ou touche D) pour revenir au direct. Stockage temporaire dans le cache de l'appli, effacé au fur et à mesure et quand l'appli passe en arrière-plan.", "On resume, the programme continues where you stopped it. A counter shows the delay behind live; tap it (or press D) to go back to live. Temporary storage in the app cache, deleted as it is played and when the app goes to the background.", "Al reanudar, el programa continúa donde lo dejó. Un contador indica el retraso respecto al directo; tóquelo (o tecla D) para volver al directo. Almacenamiento temporal en la caché de la aplicación, borrado sobre la marcha y al pasar a segundo plano.", "Beim Fortsetzen läuft die Sendung dort weiter, wo Sie sie angehalten haben. Ein Zähler zeigt die Verzögerung zum Live-Bild; tippen Sie darauf (oder Taste D), um zum Live-Bild zurückzukehren. Zwischenspeicher im App-Cache, laufend gelöscht und wenn die App in den Hintergrund geht.", "Alla ripresa, il programma continua da dove l'avevate fermato. Un contatore indica il ritardo sulla diretta; toccatelo (o tasto D) per tornare alla diretta. Memoria temporanea nella cache dell'app, cancellata man mano e quando l'app passa in secondo piano.", "Ao retomar, o programa continua onde o parou. Um contador indica o atraso em relação ao direto; toque nele (ou tecla D) para voltar ao direto. Armazenamento temporário na cache da aplicação, apagado à medida e quando a aplicação passa para segundo plano."],
"ts_paused": ["En pause  ·  différé −%s", "Paused  ·  delay −%s", "En pausa  ·  diferido −%s", "Pause  ·  zeitversetzt −%s", "In pausa  ·  differita −%s", "Em pausa  ·  diferido −%s"],
"ts_delay": ["Différé −%s   ·   Direct ▶", "Delay −%s   ·   Live ▶", "Diferido −%s   ·   Directo ▶", "Zeitversetzt −%s   ·   Live ▶", "Differita −%s   ·   Diretta ▶", "Diferido −%s   ·   Direto ▶"],
"ts_live": ["Retour au direct", "Back to live", "Volver al directo", "Zurück zum Live-Bild", "Torna alla diretta", "Voltar ao direto"],
"ts_max": ["Différé maximal (30 min) atteint : la lecture reprend", "Maximum delay (30 min) reached: playback resumes", "Diferido máximo (30 min) alcanzado: la reproducción continúa", "Maximale Verzögerung (30 min) erreicht: Wiedergabe läuft weiter", "Differita massima (30 min) raggiunta: la riproduzione riprende", "Diferido máximo (30 min) atingido: a reprodução continua"],
"guide_unexpected": ["réponse inattendue (%d octets) :", "unexpected response (%d bytes):", "respuesta inesperada (%d bytes):", "unerwartete Antwort (%d Byte):", "risposta inattesa (%d byte):", "resposta inesperada (%d bytes):"],

# ---- enregistrements programmés (Sched.kt)
"sched_add": ["● Programmer l'enregistrement", "● Schedule the recording", "● Programar la grabación", "● Aufnahme planen", "● Programma la registrazione", "● Agendar a gravação"],
"sched_cancel": ["✕ Annuler l'enregistrement programmé", "✕ Cancel the scheduled recording", "✕ Cancelar la grabación programada", "✕ Geplante Aufnahme abbrechen", "✕ Annulla la registrazione programmata", "✕ Cancelar a gravação agendada"],
"sched_cancel_q": ["Annuler l'enregistrement programmé ?\n\n%1$s — %2$s\n%3$s", "Cancel the scheduled recording?\n\n%1$s — %2$s\n%3$s", "¿Cancelar la grabación programada?\n\n%1$s — %2$s\n%3$s", "Geplante Aufnahme abbrechen?\n\n%1$s — %2$s\n%3$s", "Annullare la registrazione programmata?\n\n%1$s — %2$s\n%3$s", "Cancelar a gravação agendada?\n\n%1$s — %2$s\n%3$s"],
"sched_done": ["Enregistrement programmé : %1$s — %2$s, %3$s", "Recording scheduled: %1$s — %2$s, %3$s", "Grabación programada: %1$s — %2$s, %3$s", "Aufnahme geplant: %1$s — %2$s, %3$s", "Registrazione programmata: %1$s — %2$s, %3$s", "Gravação agendada: %1$s — %2$s, %3$s"],
"sched_ended": ["Cette émission est terminée", "This programme has ended", "Este programa ha terminado", "Diese Sendung ist vorbei", "Questo programma è terminato", "Este programa já terminou"],
"sched_missed": ["Enregistrement programmé manqué (appareil éteint ?) : %s", "Scheduled recording missed (device switched off?): %s", "Grabación programada perdida (¿dispositivo apagado?): %s", "Geplante Aufnahme verpasst (Gerät ausgeschaltet?): %s", "Registrazione programmata persa (dispositivo spento?): %s", "Gravação agendada perdida (dispositivo desligado?): %s"],
"sched_line": ["Programmé · %1$s", "Scheduled · %1$s", "Programado · %1$s", "Geplant · %1$s", "Programmato · %1$s", "Agendado · %1$s"],

# ---- chaînes renommées / masquées / réordonnées (ChEdit.kt)
"ch_rename": ["Renommer…", "Rename…", "Cambiar nombre…", "Umbenennen…", "Rinomina…", "Mudar o nome…"],
"ch_hide": ["Masquer de la liste", "Hide from the list", "Ocultar de la lista", "Aus der Liste ausblenden", "Nascondi dall'elenco", "Ocultar da lista"],
"ch_up": ["▲ Monter", "▲ Move up", "▲ Subir", "▲ Nach oben", "▲ Su", "▲ Subir"],
"ch_down": ["▼ Descendre", "▼ Move down", "▼ Bajar", "▼ Nach unten", "▼ Giù", "▼ Descer"],
"ch_orig": ["Nom d'origine : %s", "Original name: %s", "Nombre original: %s", "Originalname: %s", "Nome originale: %s", "Nome original: %s"],
"ch_orig_btn": ["Nom d'origine", "Original name", "Nombre original", "Originalname", "Nome originale", "Nome original"],
"ch_showall": ["Chaînes masquées : tout afficher", "Hidden channels: show all", "Canales ocultos: mostrar todo", "Ausgeblendete Sender: alle anzeigen", "Canali nascosti: mostra tutto", "Canais ocultos: mostrar tudo"],
"ch_hidden_n": ["%d chaîne(s) masquée(s)", "%d hidden channel(s)", "%d canal(es) oculto(s)", "%d ausgeblendete(r) Sender", "%d canale/i nascosto/i", "%d canal(is) oculto(s)"],

# ---- HUD, PIP, synchro audio
"set_audio_delay": ["Synchro audio", "Audio delay", "Retardo de audio", "Audio-Verzögerung", "Ritardo audio", "Atraso do áudio"],
"set_hud": ["Incrustation HUD (durée)", "HUD overlay (duration)", "Superposición HUD (duración)", "HUD-Einblendung (Dauer)", "Sovrimpressione HUD (durata)", "Sobreposição HUD (duração)"],
"set_pip_size": ["Taille du PIP (% de la largeur de l'image)", "PiP size (% of the picture width)", "Tamaño del PiP (% del ancho de la imagen)", "PiP-Größe (% der Bildbreite)", "Dimensione del PiP (% della larghezza dell'immagine)", "Tamanho do PiP (% da largura da imagem)"],
}

PLURALS = {
"rec_notif_title": [
    ("%d enregistrement en cours", "%d enregistrements en cours"),
    ("%d recording in progress", "%d recordings in progress"),
    ("%d grabación en curso", "%d grabaciones en curso"),
    ("%d Aufnahme läuft", "%d Aufnahmen laufen"),
    ("%d registrazione in corso", "%d registrazioni in corso"),
    ("%d gravação em curso", "%d gravações em curso"),
],
}

ARRAYS = {
"cache_labels": [
    ["300 ms", "1 s", "2 s", "3 s", "5 s"]] * 6,
"deint_labels": [
    ["Désactivé", "Yadif", "Yadif 2x (fluide)", "Bob", "Linéaire", "Mélange"],
    ["Off", "Yadif", "Yadif 2x (smooth)", "Bob", "Linear", "Blend"],
    ["Desactivado", "Yadif", "Yadif 2x (fluido)", "Bob", "Lineal", "Mezcla"],
    ["Aus", "Yadif", "Yadif 2x (flüssig)", "Bob", "Linear", "Mischen"],
    ["Disattivato", "Yadif", "Yadif 2x (fluido)", "Bob", "Lineare", "Miscela"],
    ["Desativado", "Yadif", "Yadif 2x (fluido)", "Bob", "Linear", "Mistura"]],
"aspect_labels": [
    [d, "16:9", "4:3", "16:10", "21:9", "2.35:1"] for d in ["Par défaut", "Default", "Predeterminado", "Standard", "Predefinito", "Predefinido"]],
"margin_labels": [
    ["0 min", "5 min", "10 min", "15 min", "30 min"]] * 6,
"lang_labels": [
    [d, "Français", "English", "Español", "Deutsch", "Italiano", "Português"] for d in
    ["Langue du système", "System language", "Idioma del sistema", "Systemsprache", "Lingua di sistema", "Idioma do sistema"]],
"hud_labels": [[n, "3 s", "5 s", "8 s", "10 s"] for n in ['aucune (touche I seulement)', 'none (I key only)', 'ninguna (solo tecla I)', 'keine (nur Taste I)', 'nessuna (solo tasto I)', 'nenhuma (só tecla I)']],
"pip_labels": [["15 %", "20 %", "25 %", "32 %", "40 %", "50 %"]] * 6,
"audio_delay_labels": [["−500 ms", "−250 ms", "−100 ms", "0", "+100 ms", "+250 ms", "+500 ms"]] * 6,
"timefmt_labels": [
    ["Celui du système (automatique)", "24 heures (20:30)", "12 heures (8:30 PM)"],
    ["System setting (automatic)", "24-hour (20:30)", "12-hour (8:30 PM)"],
    ["El del sistema (automático)", "24 horas (20:30)", "12 horas (8:30 PM)"],
    ["Wie im System (automatisch)", "24 Stunden (20:30)", "12 Stunden (8:30 PM)"],
    ["Quello di sistema (automatico)", "24 ore (20:30)", "12 ore (8:30 PM)"],
    ["O do sistema (automático)", "24 horas (20:30)", "12 horas (8:30 PM)"]],
}
ARRAY_VALUES = {
"timefmt_values": ["0", "1", "2"],
"hud_values": ["0", "3", "5", "8", "10"],
"pip_values": ["15", "20", "25", "32", "40", "50"],
"audio_delay_values": ["-500", "-250", "-100", "0", "100", "250", "500"],
"cache_values": ["300", "1000", "2000", "3000", "5000"],
"deint_values": ["off", "yadif", "yadif2x", "bob", "linear", "blend"],
"aspect_values": ["", "16:9", "4:3", "16:10", "21:9", "235:100"],
"margin_values": ["0", "5", "10", "15", "30"],
"lang_values": ["", "fr", "en", "es", "de", "it", "pt"],
}


def esc(s: str) -> str:
    s = s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    s = s.replace("\\", "\\\\").replace("'", "\\'").replace('"', '\\"').replace("\n", "\\n")
    if s[:1] in ("@", "?"):
        s = "\\" + s
    return s


def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "app", "src", "main", "res")
    for li, lang in enumerate(LANGS):
        d = os.path.join(root, "values" if lang == "en" else "values-" + lang)
        os.makedirs(d, exist_ok=True)
        out = ['<?xml version="1.0" encoding="utf-8"?>',
               "<!-- Généré par tools/gen_strings.py : modifier la table du script, pas ce fichier. -->",
               '<resources xmlns:tools="http://schemas.android.com/tools">']
        for k, v in S.items():
            extra = ' formatted="false"' if "%%" in v[li] and "%d" not in v[li] and "%s" not in v[li] else ""
            tl = ""
            out.append(f'    <string name="{k}"{extra}{tl}>{esc(v[li])}</string>')
        for k, v in PLURALS.items():
            one, other = v[li]
            out.append(f'    <plurals name="{k}">')
            out.append(f'        <item quantity="one">{esc(one)}</item>')
            out.append(f'        <item quantity="other">{esc(other)}</item>')
            out.append("    </plurals>")
        for k, v in ARRAYS.items():
            out.append(f'    <string-array name="{k}">')
            out += [f"        <item>{esc(x)}</item>" for x in v[li]]
            out.append("    </string-array>")
        if lang == "en":
            for k, v in ARRAY_VALUES.items():
                out.append(f'    <string-array name="{k}" translatable="false">')
                out += [f"        <item>{esc(x)}</item>" for x in v]
                out.append("    </string-array>")
        out.append("</resources>")
        with open(os.path.join(d, "strings.xml"), "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(out) + "\n")
    print("ok:", len(S), "textes,", len(LANGS), "langues")


if __name__ == "__main__":
    main()
