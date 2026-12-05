#!/usr/bin/env python3
"""Génère Resources/<langue>.lproj/Localizable.strings (6 langues) pour la version macOS.

Ordre des colonnes : fr, en, es, de, it, pt (comme src/lang_table.h de la version Windows,
dont les textes sont repris ; même table que android/tools/gen_strings.py, plus les textes
propres au Mac dans MAC ci-dessous).

Les formats Android « %s / %1$s / %d » deviennent « %@ / %1$@ / %ld » (String(format:) en Swift).

Usage : python tools/gen_strings.py   (depuis le dossier macos/)
"""
import os
import re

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
"set_tuner_help": ["Modèle, firmware, scan des chaînes", "Model, firmware, channel scan", "Modelo, firmware, búsqueda de canales", "Modell, Firmware, Sendersuchlauf", "Modello, firmware, ricerca canali", "Modelo, firmware, procura de canais"],
"set_updchk": ["Signaler les nouvelles versions", "Report new versions", "Avisar de nuevas versiones", "Neue Versionen melden", "Segnala nuove versioni", "Avisar de novas versões"],
"set_updnow": ["Vérifier maintenant", "Check now", "Comprobar ahora", "Jetzt prüfen", "Verifica ora", "Verificar agora"],
}

# ---- textes propres à la version macOS (menus, fenêtres, corbeille…)
MAC = {
"menu_about": ["À propos de HomeRun Player", "About HomeRun Player", "Acerca de HomeRun Player", "Über HomeRun Player", "Informazioni su HomeRun Player", "Acerca do HomeRun Player"],
"menu_settings": ["Paramètres…", "Settings…", "Ajustes…", "Einstellungen…", "Impostazioni…", "Definições…"],
"menu_hide": ["Masquer HomeRun Player", "Hide HomeRun Player", "Ocultar HomeRun Player", "HomeRun Player ausblenden", "Nascondi HomeRun Player", "Ocultar HomeRun Player"],
"menu_hide_others": ["Masquer les autres", "Hide Others", "Ocultar otros", "Andere ausblenden", "Nascondi altre", "Ocultar outros"],
"menu_show_all": ["Tout afficher", "Show All", "Mostrar todo", "Alle einblenden", "Mostra tutte", "Mostrar tudo"],
"menu_quit": ["Quitter HomeRun Player", "Quit HomeRun Player", "Salir de HomeRun Player", "HomeRun Player beenden", "Esci da HomeRun Player", "Sair do HomeRun Player"],
"menu_edit": ["Édition", "Edit", "Edición", "Bearbeiten", "Modifica", "Editar"],
"menu_cut": ["Couper", "Cut", "Cortar", "Ausschneiden", "Taglia", "Cortar"],
"menu_copy": ["Copier", "Copy", "Copiar", "Kopieren", "Copia", "Copiar"],
"menu_paste": ["Coller", "Paste", "Pegar", "Einsetzen", "Incolla", "Colar"],
"menu_select_all": ["Tout sélectionner", "Select All", "Seleccionar todo", "Alles auswählen", "Seleziona tutto", "Selecionar tudo"],
"menu_tv": ["Télévision", "Television", "Televisión", "Fernsehen", "Televisione", "Televisão"],
"menu_next": ["Chaîne suivante", "Next channel", "Canal siguiente", "Nächster Sender", "Canale successivo", "Canal seguinte"],
"menu_prev": ["Chaîne précédente", "Previous channel", "Canal anterior", "Vorheriger Sender", "Canale precedente", "Canal anterior"],
"menu_list": ["Afficher / masquer la liste", "Show / hide the list", "Mostrar / ocultar la lista", "Liste ein-/ausblenden", "Mostra / nascondi l'elenco", "Mostrar / ocultar a lista"],
"menu_mute": ["Couper / rétablir le son", "Mute / unmute", "Silenciar / activar sonido", "Ton aus / an", "Disattiva / riattiva audio", "Cortar / repor o som"],
"menu_vol_up": ["Monter le volume", "Volume up", "Subir volumen", "Lauter", "Alza il volume", "Aumentar o volume"],
"menu_vol_down": ["Baisser le volume", "Volume down", "Bajar volumen", "Leiser", "Abbassa il volume", "Diminuir o volume"],
"menu_audio_next": ["Piste audio suivante", "Next audio track", "Pista de audio siguiente", "Nächste Tonspur", "Traccia audio successiva", "Faixa de áudio seguinte"],
"menu_spu_next": ["Sous-titres suivants", "Next subtitles", "Subtítulos siguientes", "Nächste Untertitel", "Sottotitoli successivi", "Legendas seguintes"],
"menu_reload": ["Recharger la playlist", "Reload the playlist", "Recargar la lista", "Playlist neu laden", "Ricarica la playlist", "Recarregar a lista"],
"menu_window": ["Fenêtre", "Window", "Ventana", "Fenster", "Finestra", "Janela"],
"menu_minimize": ["Placer dans le Dock", "Minimize", "Minimizar", "Im Dock ablegen", "Contrai", "Minimizar"],
"menu_zoom": ["Réduire/agrandir", "Zoom", "Zoom", "Zoomen", "Zoom", "Zoom"],
"menu_close": ["Fermer", "Close", "Cerrar", "Schließen", "Chiudi", "Fechar"],
"menu_player": ["Lecteur", "Player", "Reproductor", "Player", "Lettore", "Leitor"],
"ok": ["OK", "OK", "Aceptar", "OK", "OK", "OK"],
"cancel": ["Annuler", "Cancel", "Cancelar", "Abbrechen", "Annulla", "Cancelar"],
"close": ["Fermer", "Close", "Cerrar", "Schließen", "Chiudi", "Fechar"],
"pip_float": ["Fenêtre flottante (PIP système)", "Floating window (system PiP)", "Ventana flotante (PiP del sistema)", "Schwebendes Fenster (System-PiP)", "Finestra mobile (PiP di sistema)", "Janela flutuante (PiP do sistema)"],
"pip_float_back": ["Remettre l'image dans la fenêtre", "Put the picture back in the window", "Devolver la imagen a la ventana", "Bild ins Fenster zurückholen", "Riporta l'immagine nella finestra", "Devolver a imagem à janela"],
"pip_none": ["Aucune chaîne dans l'encart", "No channel in the inset", "Ningún canal en el recuadro", "Kein Sender im Bild-im-Bild", "Nessun canale nel riquadro", "Nenhum canal no recorte"],
"rec_trash_msg": ["Mettre « %s » à la corbeille ?", "Move “%s” to the Trash?", "¿Mover «%s» a la papelera?", "„%s“ in den Papierkorb legen?", "Spostare «%s» nel cestino?", "Mover «%s» para o lixo?"],
"rec_trash": ["Mettre à la corbeille", "Move to Trash", "Mover a la papelera", "In den Papierkorb", "Sposta nel cestino", "Mover para o lixo"],
"rec_open_folder": ["Ouvrir le dossier", "Open folder", "Abrir carpeta", "Ordner öffnen", "Apri cartella", "Abrir pasta"],
"rec_choose_folder": ["Dossier des enregistrements…", "Recordings folder…", "Carpeta de grabaciones…", "Aufnahmeordner…", "Cartella registrazioni…", "Pasta das gravações…"],
"rec_scheduled": ["Programmé · %1$s · %2$s – %3$s", "Scheduled · %1$s · %2$s – %3$s", "Programada · %1$s · %2$s – %3$s", "Geplant · %1$s · %2$s – %3$s", "Programmata · %1$s · %2$s – %3$s", "Agendada · %1$s · %2$s – %3$s"],
"rec_scheduled_osd": ["Enregistrement programmé : %1$s à %2$s", "Recording scheduled: %1$s at %2$s", "Grabación programada: %1$s a las %2$s", "Aufnahme geplant: %1$s um %2$s", "Registrazione programmata: %1$s alle %2$s", "Gravação agendada: %1$s às %2$s"],
"rec_cancel_sched": ["Annuler la programmation", "Cancel the schedule", "Cancelar la programación", "Planung aufheben", "Annulla la programmazione", "Cancelar o agendamento"],
"rec_sched_note": ["Les enregistrements programmés démarrent si HomeRun Player est ouvert à l'heure prévue.", "Scheduled recordings start if HomeRun Player is open at the planned time.", "Las grabaciones programadas empiezan si HomeRun Player está abierto a la hora prevista.", "Geplante Aufnahmen starten, wenn HomeRun Player zur geplanten Zeit geöffnet ist.", "Le registrazioni programmate partono se HomeRun Player è aperto all'ora prevista.", "As gravações agendadas começam se o HomeRun Player estiver aberto à hora prevista."],
"rec_dur": ["Durée", "Duration", "Duración", "Dauer", "Durata", "Duração"],
"quit_recording": ["Des enregistrements sont en cours. Quitter les arrêtera.", "Recordings are in progress. Quitting will stop them.", "Hay grabaciones en curso. Salir las detendrá.", "Es laufen Aufnahmen. Beenden stoppt sie.", "Ci sono registrazioni in corso. Uscire le fermerà.", "Há gravações em curso. Sair vai pará-las."],
"quit_anyway": ["Quitter", "Quit", "Salir", "Beenden", "Esci", "Sair"],
"update_banner_mac": ["Nouvelle version %s disponible", "New version %s available", "Nueva versión %s disponible", "Neue Version %s verfügbar", "Nuova versione %s disponibile", "Nova versão %s disponível"],
"update_download": ["Télécharger", "Download", "Descargar", "Herunterladen", "Scarica", "Transferir"],
"update_ignore": ["Ignorer", "Ignore", "Ignorar", "Ignorieren", "Ignora", "Ignorar"],
"set_lang_restart": ["La langue de l'interface change au prochain démarrage.", "The interface language changes at the next start.", "El idioma de la interfaz cambia en el próximo inicio.", "Die Oberflächensprache ändert sich beim nächsten Start.", "La lingua dell'interfaccia cambia al prossimo avvio.", "O idioma da interface muda no próximo arranque."],
"set_apply": ["Appliquer", "Apply", "Aplicar", "Übernehmen", "Applica", "Aplicar"],
"set_rec_dir": ["Dossier des enregistrements", "Recordings folder", "Carpeta de grabaciones", "Aufnahmeordner", "Cartella registrazioni", "Pasta das gravações"],
"set_choose": ["Choisir…", "Choose…", "Elegir…", "Auswählen…", "Scegli…", "Escolher…"],
"set_tuner_btn": ["Tuner HDHomeRun…", "HDHomeRun tuner…", "Sintonizador HDHomeRun…", "HDHomeRun-Tuner…", "Sintonizzatore HDHomeRun…", "Sintonizador HDHomeRun…"],
"guide_now": ["Maintenant", "Now", "Ahora", "Jetzt", "Adesso", "Agora"],
"guide_record_sched": ["Programmer l'enregistrement", "Schedule the recording", "Programar la grabación", "Aufnahme planen", "Programma la registrazione", "Agendar a gravação"],
"rec_position": ["%1$s / %2$s", "%1$s / %2$s", "%1$s / %2$s", "%1$s / %2$s", "%1$s / %2$s", "%1$s / %2$s"],
# Format de l'heure (TimeFormat.swift) — src/lang_table.h, « Windows » remplacé par « système »
"set_timefmt": ["Format de l'heure", "Time format", "Formato de hora", "Zeitformat", "Formato dell'ora", "Formato da hora"],
"timefmt_system": ["Celui du système (automatique)", "System setting (automatic)", "El del sistema (automático)", "Wie im System (automatisch)", "Quello del sistema (automatico)", "O do sistema (automático)"],
"timefmt_24": ["24 heures (20:30)", "24-hour (20:30)", "24 horas (20:30)", "24 Stunden (20:30)", "24 ore (20:30)", "24 horas (20:30)"],
"timefmt_12": ["12 heures (8:30 PM)", "12-hour (8:30 PM)", "12 horas (8:30 PM)", "12 Stunden (8:30 PM)", "12 ore (8:30 PM)", "12 horas (8:30 PM)"],
"sched_missed": ["Enregistrement programmé manqué (application fermée ?) : %1$s — %2$s", "Scheduled recording missed (application closed?): %1$s — %2$s", "Grabación programada perdida (¿aplicación cerrada?): %1$s — %2$s", "Geplante Aufnahme verpasst (Anwendung geschlossen?): %1$s — %2$s", "Registrazione programmata persa (applicazione chiusa?): %1$s — %2$s", "Gravação agendada perdida (aplicação fechada?): %1$s — %2$s"],
"quit_scheduled": ["%d enregistrement(s) programmé(s) : HomeRun Player doit rester ouvert à l'heure prévue, sinon ils seront manqués.", "%d scheduled recording(s): HomeRun Player must stay open at the planned time, otherwise they will be missed.", "%d grabación(es) programada(s): HomeRun Player debe permanecer abierto a la hora prevista; si no, se perderán.", "%d geplante Aufnahme(n): HomeRun Player muss zur geplanten Zeit geöffnet bleiben, sonst werden sie verpasst.", "%d registrazione/i programmata/e: HomeRun Player deve restare aperto all'ora prevista, altrimenti saranno perse.", "%d gravação(ões) agendada(s): o HomeRun Player tem de ficar aberto à hora prevista, senão serão perdidas."],
"set_hud": ["Incrustation (secondes, 0 = aucune)", "On-screen info (seconds, 0 = none)", "Superposición (segundos, 0 = ninguna)", "Einblendung (Sekunden, 0 = keine)", "Sovrimpressione (secondi, 0 = nessuna)", "Sobreposição (segundos, 0 = nenhuma)"],
"ts_paused": ["En pause  ·  différé −%s", "Paused  ·  delay −%s", "En pausa  ·  diferido −%s", "Pause  ·  zeitversetzt −%s", "In pausa  ·  differita −%s", "Em pausa  ·  diferido −%s"],
"ts_delay": ["Différé −%s   ·   Direct ▶", "Delay −%s   ·   Live ▶", "Diferido −%s   ·   Directo ▶", "Zeitversetzt −%s   ·   Live ▶", "Differita −%s   ·   Diretta ▶", "Diferido −%s   ·   Direto ▶"],
"ts_live": ["Retour au direct", "Back to live", "Volver al directo", "Zurück zum Live-Bild", "Torna alla diretta", "Voltar ao direto"],
"ts_max": ["Différé maximal (30 min) atteint : la lecture reprend", "Maximum delay (30 min) reached: playback resumes", "Diferido máximo (30 min) alcanzado: la reproducción continúa", "Maximale Verzögerung (30 min) erreicht: Wiedergabe läuft weiter", "Differita massima (30 min) raggiunta: la riproduzione riprende", "Diferido máximo (30 min) atingido: a reprodução continua"],
"set_ts": ["Pause en différé : la pause garde le direct en mémoire (30 min au plus)", "Time-shift pause: pausing keeps the live stream in memory (up to 30 min)", "Pausa en diferido: la pausa guarda el directo en memoria (30 min como máximo)", "Zeitversetzte Pause: Die Pause speichert das Live-Bild (höchstens 30 min)", "Pausa in differita: la pausa tiene in memoria la diretta (30 min al massimo)", "Pausa em diferido: a pausa guarda o direto em memória (30 min no máximo)"],
"set_ts_help": ["À la reprise (Espace), l'émission continue là où vous l'aviez arrêtée. Un compteur indique le retard sur le direct ; touche D ou clic sur le compteur : retour au direct. Mémoire dans un fichier temporaire, effacé au fur et à mesure. Chaînes du tuner, un seul tuner utilisé.", "When you resume (Space), the programme continues where you stopped it. A counter shows how far behind live you are; press D or click the counter to go back to live. Kept in a temporary file, deleted as you watch. Tuner channels, one tuner only.", "Al reanudar (Espacio), el programa continúa donde lo dejó. Un contador indica el retraso respecto al directo; tecla D o clic en el contador: volver al directo. Se guarda en un archivo temporal que se borra sobre la marcha. Canales del sintonizador, un solo sintonizador.", "Beim Fortsetzen (Leertaste) läuft die Sendung dort weiter, wo Sie angehalten haben. Ein Zähler zeigt den Rückstand zum Live-Bild; Taste D oder Klick auf den Zähler: zurück zum Live-Bild. Gespeichert in einer temporären Datei, die laufend gelöscht wird. Tuner-Sender, nur ein Tuner.", "Alla ripresa (Spazio), il programma continua da dove l'avevate fermato. Un contatore indica il ritardo sulla diretta; tasto D o clic sul contatore: torna alla diretta. Memoria in un file temporaneo, cancellato man mano. Canali del sintonizzatore, un solo sintonizzatore.", "Ao retomar (Espaço), o programa continua onde o parou. Um contador indica o atraso em relação ao direto; tecla D ou clique no contador: voltar ao direto. Guardado num ficheiro temporário, apagado à medida. Canais do sintonizador, um só sintonizador."],
"ch_title": ["Chaînes", "Channels", "Canales", "Sender", "Canali", "Canais"],
"ch_count": ["Chaînes  (%1$d, dont %2$d visibles)", "Channels  (%1$d, %2$d visible)", "Canales  (%1$d, %2$d visibles)", "Sender  (%1$d, davon %2$d sichtbar)", "Canali  (%1$d, di cui %2$d visibili)", "Canais  (%1$d, %2$d visíveis)"],
"ch_up": ["▲ Monter", "▲ Move up", "▲ Subir", "▲ Nach oben", "▲ Su", "▲ Subir"],
"ch_down": ["▼ Descendre", "▼ Move down", "▼ Bajar", "▼ Nach unten", "▼ Giù", "▼ Descer"],
"ch_rename_mac": ["Renommer…", "Rename…", "Cambiar nombre…", "Umbenennen…", "Rinomina…", "Mudar o nome…"],
"ch_orig": ["Nom d'origine", "Original name", "Nombre original", "Originalname", "Nome originale", "Nome original"],
"ch_showall": ["Tout afficher", "Show all", "Mostrar todo", "Alle anzeigen", "Mostra tutto", "Mostrar tudo"],
"ch_menu_rename": ["Renommer…", "Rename…", "Cambiar nombre…", "Umbenennen…", "Rinomina…", "Mudar o nome…"],
"ch_menu_hide": ["Masquer de la liste", "Hide from the list", "Ocultar de la lista", "Aus der Liste ausblenden", "Nascondi dall'elenco", "Ocultar da lista"],
"ch_help_mac": ["Décochez une chaîne pour la masquer de la liste.  Double-clic : regarder ;  F2 : renommer ;  ⌥↑ / ⌥↓ : déplacer.", "Untick a channel to hide it from the list.  Double-click: watch;  F2: rename;  ⌥↑ / ⌥↓: move.", "Desmarque un canal para ocultarlo de la lista.  Doble clic: ver;  F2: cambiar nombre;  ⌥↑ / ⌥↓: mover.", "Sender abwählen, um ihn aus der Liste auszublenden.  Doppelklick: ansehen;  F2: umbenennen;  ⌥↑ / ⌥↓: verschieben.", "Deseleziona un canale per nasconderlo dall'elenco.  Doppio clic: guarda;  F2: rinomina;  ⌥↑ / ⌥↓: sposta.", "Desmarque um canal para o ocultar da lista.  Duplo clique: ver;  F2: mudar o nome;  ⌥↑ / ⌥↓: mover."],
"net_unexpected": ["réponse inattendue (%1$d octets) : %2$s", "unexpected response (%1$d bytes): %2$s", "respuesta inesperada (%1$d bytes): %2$s", "unerwartete Antwort (%1$d Bytes): %2$s", "risposta inattesa (%1$d byte): %2$s", "resposta inesperada (%1$d bytes): %2$s"],
"pl_empty": ["(vide)", "(empty)", "(vacía)", "(leer)", "(vuota)", "(vazia)"],
"pl_n": ["Playlist %d", "Playlist %d", "Lista %d", "Playlist %d", "Playlist %d", "Lista %d"],
"set_pl": ["Playlist :", "Playlist:", "Lista:", "Playlist:", "Playlist:", "Lista:"],
"set_pl_name": ["Nom :", "Name:", "Nombre:", "Name:", "Nome:", "Nome:"],
"set_xmltv": ["Guide TV XMLTV :", "XMLTV TV guide:", "Guía XMLTV:", "XMLTV-Programm:", "Guida XMLTV:", "Guia XMLTV:"],
"set_xmltv_help": ["Guide TV XMLTV de cette playlist (adresse ou fichier .xml, .xml.gz, .zip ; vide = guide annoncé par la playlist, sinon guide du HDHomeRun). ⌘1 … ⌘5 : playlist 1 à 5.", "XMLTV TV guide for this playlist (address or .xml, .xml.gz, .zip file; empty = guide announced by the playlist, otherwise the HDHomeRun guide). ⌘1 … ⌘5: playlist 1 to 5.", "Guía XMLTV de esta lista (dirección o archivo .xml, .xml.gz, .zip; vacío = guía anunciada por la lista, si no la del HDHomeRun). ⌘1 … ⌘5: lista 1 a 5.", "XMLTV-Programm für diese Playlist (Adresse oder Datei .xml, .xml.gz, .zip; leer = von der Playlist angegebenes Programm, sonst HDHomeRun-Programm). ⌘1 … ⌘5: Playlist 1 bis 5.", "Guida XMLTV di questa playlist (indirizzo o file .xml, .xml.gz, .zip; vuoto = guida indicata dalla playlist, altrimenti quella dell'HDHomeRun). ⌘1 … ⌘5: playlist da 1 a 5.", "Guia XMLTV desta lista (endereço ou ficheiro .xml, .xml.gz, .zip; vazio = guia indicado pela lista, senão o do HDHomeRun). ⌘1 … ⌘5: lista 1 a 5."],
"xmltv_choose": ["Choisir un guide TV XMLTV", "Choose an XMLTV TV guide", "Elegir una guía XMLTV", "XMLTV-Programm auswählen", "Scegli una guida XMLTV", "Escolher um guia XMLTV"],
"guide_need_xmltv": ["Guide TV : indiquez un guide XMLTV pour cette playlist (⚙ Paramètres)", "TV guide: enter an XMLTV guide for this playlist (⚙ Settings)", "Guía de TV: indique una guía XMLTV para esta lista (⚙ Ajustes)", "TV-Programm: XMLTV-Programm für diese Playlist angeben (⚙ Einstellungen)", "Guida TV: indicate una guida XMLTV per questa playlist (⚙ Impostazioni)", "Guia de TV: indique um guia XMLTV para esta lista (⚙ Definições)"],
"guide_xml_linked": ["Guide XMLTV : %1$d chaînes de la liste reliées, jusqu'à %2$s", "XMLTV guide: %1$d channels of the list matched, until %2$s", "Guía XMLTV: %1$d canales de la lista enlazados, hasta %2$s", "XMLTV-Programm: %1$d Sender der Liste zugeordnet, bis %2$s", "Guida XMLTV: %1$d canali della lista collegati, fino a %2$s", "Guia XMLTV: %1$d canais da lista ligados, até %2$s"],
"guide_unavailable": ["Guide TV indisponible : %s", "TV guide unavailable: %s", "Guía de TV no disponible: %s", "TV-Programm nicht verfügbar: %s", "Guida TV non disponibile: %s", "Guia de TV indisponível: %s"],
"xmltv_damaged": ["guide XMLTV : archive endommagée", "XMLTV guide: damaged archive", "guía XMLTV: archivo dañado", "XMLTV-Programm: Archiv beschädigt", "guida XMLTV: archivio danneggiato", "guia XMLTV: arquivo danificado"],
"xmltv_empty": ["guide XMLTV : archive vide", "XMLTV guide: empty archive", "guía XMLTV: archivo vacío", "XMLTV-Programm: Archiv leer", "guida XMLTV: archivio vuoto", "guia XMLTV: arquivo vazio"],
"xmltv_method": ["guide XMLTV : compression non prise en charge", "XMLTV guide: unsupported compression", "guía XMLTV: compresión no admitida", "XMLTV-Programm: Komprimierung nicht unterstützt", "guida XMLTV: compressione non supportata", "guia XMLTV: compressão não suportada"],
"xmltv_big": ["guide XMLTV trop gros ou illisible", "XMLTV guide too large or unreadable", "guía XMLTV demasiado grande o ilegible", "XMLTV-Programm zu groß oder unlesbar", "guida XMLTV troppo grande o illeggibile", "guia XMLTV demasiado grande ou ilegível"],
"xmltv_not": ["ce fichier n'est pas un guide XMLTV", "this file is not an XMLTV guide", "este archivo no es una guía XMLTV", "diese Datei ist kein XMLTV-Programm", "questo file non è una guida XMLTV", "este ficheiro não é um guia XMLTV"],
"xmltv_noprog": ["le guide XMLTV ne contient aucun programme pour les prochains jours", "the XMLTV guide has no programmes for the coming days", "la guía XMLTV no contiene programas para los próximos días", "das XMLTV-Programm enthält keine Sendungen für die nächsten Tage", "la guida XMLTV non contiene programmi per i prossimi giorni", "o guia XMLTV não contém programas para os próximos dias"],
"menu_playlists": ["Playlists", "Playlists", "Listas", "Playlists", "Playlist", "Listas"],
"grp_all": ["Toutes les chaînes (%d)", "All channels (%d)", "Todos los canales (%d)", "Alle Sender (%d)", "Tutti i canali (%d)", "Todos os canais (%d)"],
"grp_none": ["Sans groupe", "No group", "Sin grupo", "Ohne Gruppe", "Senza gruppo", "Sem grupo"],
"ctx_show_web": ["Afficher les liens YouTube, Dailymotion et Twitch (souvent illisibles)", "Show YouTube, Dailymotion and Twitch links (often unplayable)", "Mostrar los enlaces de YouTube, Dailymotion y Twitch (a menudo ilegibles)", "YouTube-, Dailymotion- und Twitch-Links anzeigen (oft nicht abspielbar)", "Mostra i link YouTube, Dailymotion e Twitch (spesso illeggibili)", "Mostrar as ligações YouTube, Dailymotion e Twitch (muitas vezes ilegíveis)"],
"dead_iptv": ["Cette chaîne ne répond pas : son flux est peut-être arrêté ou réservé à un autre pays.\nChoisissez une autre chaîne.", "This channel is not responding: its stream may be down or limited to another country.\nChoose another channel.", "Este canal no responde: su emisión puede estar caída o limitada a otro país.\nElija otro canal.", "Dieser Sender antwortet nicht: Sein Stream ist vielleicht abgeschaltet oder auf ein anderes Land beschränkt.\nWählen Sie einen anderen Sender.", "Questo canale non risponde: il suo flusso potrebbe essere spento o riservato a un altro paese.\nScegliete un altro canale.", "Este canal não responde: a sua emissão pode estar parada ou reservada a outro país.\nEscolha outro canal."],
# Détection du HDHomeRun (Discover.swift) — textes repris de src/lang_table.h, adaptés au Mac
"set_detect": ["Détecter le HDHomeRun", "Detect HDHomeRun", "Detectar el HDHomeRun", "HDHomeRun suchen", "Rileva l'HDHomeRun", "Detetar o HDHomeRun"],
"disc_searching": ["Recherche des HDHomeRun sur le réseau local…", "Looking for HDHomeRun tuners on the local network…", "Buscando HDHomeRun en la red local…", "Suche nach HDHomeRun im lokalen Netzwerk…", "Ricerca degli HDHomeRun sulla rete locale…", "A procurar HDHomeRun na rede local…"],
"disc_found": ["HDHomeRun trouvé : %1$s (%2$s)", "HDHomeRun found: %1$s (%2$s)", "HDHomeRun encontrado: %1$s (%2$s)", "HDHomeRun gefunden: %1$s (%2$s)", "HDHomeRun trovato: %1$s (%2$s)", "HDHomeRun encontrado: %1$s (%2$s)"],
"disc_none_title": ["Aucun HDHomeRun trouvé sur le réseau local.", "No HDHomeRun found on the local network.", "No se encontró ningún HDHomeRun en la red local.", "Kein HDHomeRun im lokalen Netzwerk gefunden.", "Nessun HDHomeRun trovato sulla rete locale.", "Nenhum HDHomeRun encontrado na rede local."],
"disc_none": ["Vérifiez que le tuner est allumé et branché sur le même réseau que ce Mac, et que HomeRun Player est autorisé dans Réglages Système › Confidentialité et sécurité › Réseau local (macOS 15 et plus récent).",
              "Check that the tuner is on and connected to the same network as this Mac, and that HomeRun Player is allowed in System Settings › Privacy & Security › Local Network (macOS 15 and later).",
              "Compruebe que el sintonizador está encendido y conectado a la misma red que este Mac, y que HomeRun Player está permitido en Ajustes del Sistema › Privacidad y seguridad › Red local (macOS 15 y posterior).",
              "Prüfen Sie, ob der Tuner eingeschaltet und mit demselben Netzwerk wie dieser Mac verbunden ist und ob HomeRun Player unter Systemeinstellungen › Datenschutz & Sicherheit › Lokales Netzwerk erlaubt ist (macOS 15 und neuer).",
              "Verificate che il sintonizzatore sia acceso e collegato alla stessa rete di questo Mac, e che HomeRun Player sia autorizzato in Impostazioni di Sistema › Privacy e sicurezza › Rete locale (macOS 15 e successivi).",
              "Verifique se o sintonizador está ligado e na mesma rede que este Mac, e se o HomeRun Player está autorizado em Definições do Sistema › Privacidade e segurança › Rede local (macOS 15 ou posterior)."],
# Son ATSC 3.0 (AC-4) — textes repris de src/lang_table.h (version Windows), adaptés au Mac
"set_cat_ac4": ["Son ATSC 3.0 (AC-4)", "ATSC 3.0 sound (AC-4)", "Sonido ATSC 3.0 (AC-4)", "ATSC-3.0-Ton (AC-4)", "Audio ATSC 3.0 (AC-4)", "Som ATSC 3.0 (AC-4)"],
"set_ac4": ["Son des chaînes ATSC 3.0 (AC-4, États-Unis) : conversion par ffmpeg", "ATSC 3.0 channel sound (AC-4, United States): conversion with ffmpeg", "Sonido de los canales ATSC 3.0 (AC-4, Estados Unidos): conversión con ffmpeg", "Ton der ATSC-3.0-Sender (AC-4, USA): Umwandlung mit ffmpeg", "Audio dei canali ATSC 3.0 (AC-4, Stati Uniti): conversione con ffmpeg", "Som dos canais ATSC 3.0 (AC-4, Estados Unidos): conversão com ffmpeg"],
"ac4_download": ["Télécharger ffmpeg AC-4 et activer", "Download ffmpeg AC-4 and enable", "Descargar ffmpeg AC-4 y activar", "ffmpeg AC-4 herunterladen und aktivieren", "Scarica ffmpeg AC-4 e attiva", "Transferir o ffmpeg AC-4 e ativar"],
"ac4_redownload": ["Retélécharger ffmpeg AC-4", "Download ffmpeg AC-4 again", "Volver a descargar ffmpeg AC-4", "ffmpeg AC-4 erneut herunterladen", "Scarica di nuovo ffmpeg AC-4", "Transferir de novo o ffmpeg AC-4"],
"ac4_downloading": ["Téléchargement de ffmpeg AC-4…", "Downloading ffmpeg AC-4…", "Descargando ffmpeg AC-4…", "ffmpeg AC-4 wird heruntergeladen…", "Download di ffmpeg AC-4…", "A transferir o ffmpeg AC-4…"],
"ac4_info_installed": ["ffmpeg AC-4 installé. Une chaîne dont VLC ne lit pas le son passe par ffmpeg, qui convertit le son en AC-3.", "ffmpeg AC-4 installed. A channel whose sound VLC cannot play goes through ffmpeg, which converts the sound to AC-3.", "ffmpeg AC-4 instalado. Un canal cuyo sonido VLC no puede leer pasa por ffmpeg, que convierte el sonido a AC-3.", "ffmpeg AC-4 installiert. Ein Sender, dessen Ton VLC nicht abspielen kann, läuft über ffmpeg, das den Ton in AC-3 umwandelt.", "ffmpeg AC-4 installato. Un canale il cui audio VLC non sa leggere passa per ffmpeg, che converte l'audio in AC-3.", "ffmpeg AC-4 instalado. Um canal cujo som o VLC não consegue ler passa pelo ffmpeg, que converte o som para AC-3."],
"ac4_info_missing": ["VLC ne décode pas le son AC-4 des chaînes ATSC 3.0 (muettes). Le bouton installe ffmpeg (librempeg, licence AGPL), qui convertit ce son en AC-3.", "VLC cannot decode the AC-4 sound of ATSC 3.0 channels (they stay silent). The button installs ffmpeg (librempeg, AGPL licence), which converts this sound to AC-3.", "VLC no decodifica el sonido AC-4 de los canales ATSC 3.0 (quedan mudos). El botón instala ffmpeg (librempeg, licencia AGPL), que convierte ese sonido a AC-3.", "VLC kann den AC-4-Ton von ATSC-3.0-Sendern nicht dekodieren (sie bleiben stumm). Die Schaltfläche installiert ffmpeg (librempeg, AGPL-Lizenz), das diesen Ton in AC-3 umwandelt.", "VLC non decodifica l'audio AC-4 dei canali ATSC 3.0 (restano muti). Il pulsante installa ffmpeg (librempeg, licenza AGPL), che converte questo audio in AC-3.", "O VLC não descodifica o som AC-4 dos canais ATSC 3.0 (ficam mudos). O botão instala o ffmpeg (librempeg, licença AGPL), que converte esse som para AC-3."],
"ac4_converting": ["Son AC-4 : conversion par ffmpeg…", "AC-4 sound: converting with ffmpeg…", "Sonido AC-4: conversión con ffmpeg…", "AC-4-Ton: Umwandlung mit ffmpeg…", "Audio AC-4: conversione con ffmpeg…", "Som AC-4: conversão com ffmpeg…"],
"ac4_unplayable": ["Son AC-4 (ATSC 3.0) illisible par VLC : voir Paramètres › Son ATSC 3.0", "AC-4 sound (ATSC 3.0) not playable by VLC: see Settings › ATSC 3.0 sound", "Sonido AC-4 (ATSC 3.0) no legible por VLC: ver Ajustes › Sonido ATSC 3.0", "AC-4-Ton (ATSC 3.0) von VLC nicht abspielbar: siehe Einstellungen › ATSC-3.0-Ton", "Audio AC-4 (ATSC 3.0) non leggibile da VLC: vedi Impostazioni › Audio ATSC 3.0", "Som AC-4 (ATSC 3.0) ilegível pelo VLC: ver Definições › Som ATSC 3.0"],
"ac4_bad_sha": ["fichier téléchargé non conforme (empreinte SHA-256 différente)", "downloaded file does not match (different SHA-256 fingerprint)", "el archivo descargado no es conforme (huella SHA-256 distinta)", "heruntergeladene Datei stimmt nicht (anderer SHA-256-Fingerabdruck)", "file scaricato non conforme (impronta SHA-256 diversa)", "ficheiro transferido não conforme (impressão SHA-256 diferente)"],
"ac4_cannot_install": ["impossible d'installer %1$s dans %2$s", "cannot install %1$s in %2$s", "no se puede instalar %1$s en %2$s", "%1$s kann nicht in %2$s installiert werden", "impossibile installare %1$s in %2$s", "não é possível instalar %1$s em %2$s"],
"ac4_dl_failed": ["Téléchargement de ffmpeg AC-4 impossible : %s", "Cannot download ffmpeg AC-4: %s", "No se puede descargar ffmpeg AC-4: %s", "ffmpeg AC-4 kann nicht heruntergeladen werden: %s", "Impossibile scaricare ffmpeg AC-4: %s", "Não é possível transferir o ffmpeg AC-4: %s"],
"btn_size": ["▣ Taille", "▣ Size", "▣ Tamaño", "▣ Größe", "▣ Dimensione", "▣ Tamanho"],
"size_menu": ["Taille de l'image", "Picture size", "Tamaño de la imagen", "Bildgröße", "Dimensione dell'immagine", "Tamanho da imagem"],
"size_none": ["Aucune taille définie (⚙ Paramètres)", "No size defined (⚙ Settings)", "Ningún tamaño definido (⚙ Ajustes)", "Keine Größe festgelegt (⚙ Einstellungen)", "Nessuna dimensione definita (⚙ Impostazioni)", "Nenhum tamanho definido (⚙ Definições)"],
"size_osd": ["Image %1$d×%2$d", "Picture %1$d×%2$d", "Imagen %1$d×%2$d", "Bild %1$d×%2$d", "Immagine %1$d×%2$d", "Imagem %1$d×%2$d"],
"size_clipped": ["Image %1$d×%2$d : limitée par l'écran", "Picture %1$d×%2$d: limited by the screen", "Imagen %1$d×%2$d: limitada por la pantalla", "Bild %1$d×%2$d: durch den Bildschirm begrenzt", "Immagine %1$d×%2$d: limitata dallo schermo", "Imagem %1$d×%2$d: limitada pelo ecrã"],
"top_on": ["Toujours au premier plan", "Always on top", "Siempre en primer plano", "Immer im Vordergrund", "Sempre in primo piano", "Sempre em primeiro plano"],
"top_off": ["Fenêtre normale (arrière-plan possible)", "Normal window (can go behind)", "Ventana normal (puede quedar detrás)", "Normales Fenster (kann in den Hintergrund)", "Finestra normale (può andare dietro)", "Janela normal (pode ficar atrás)"],
"btn_top_on": ["▲ Premier plan", "▲ On top", "▲ Primer plano", "▲ Vordergrund", "▲ Primo piano", "▲ Primeiro plano"],
"btn_top_off": ["▽ Arrière-plan", "▽ Behind", "▽ Segundo plano", "▽ Hintergrund", "▽ Secondo piano", "▽ Segundo plano"],
"thin_border": ["Bordure fine", "Thin border", "Borde fino", "Schmaler Rahmen", "Bordo sottile", "Margem fina"],
"thin_on": ["Bordure fine : glisser l'image pour déplacer la fenêtre, B pour revenir", "Thin border: drag the picture to move the window, B to go back", "Borde fino: arrastre la imagen para mover la ventana, B para volver", "Schmaler Rahmen: Bild ziehen, um das Fenster zu bewegen, B zum Zurückkehren", "Bordo sottile: trascinate l'immagine per spostare la finestra, B per tornare", "Margem fina: arraste a imagem para mover a janela, B para voltar"],
"set_autoplay": ["Lancer la lecture automatiquement", "Start playing automatically", "Iniciar la reproducción automáticamente", "Wiedergabe automatisch starten", "Avvia la riproduzione automaticamente", "Iniciar a reprodução automaticamente"],
"set_delay": ["Synchro audio (ms)", "Audio sync (ms)", "Sincronía de audio (ms)", "Audio-Synchronisation (ms)", "Sincronia audio (ms)", "Sincronização de áudio (ms)"],
"set_delay_help": ["Positif : le son est retardé ; négatif : il est avancé (de −10000 à 10000).", "Positive: sound is delayed; negative: it comes earlier (−10000 to 10000).", "Positivo: el sonido se retrasa; negativo: se adelanta (de −10000 a 10000).", "Positiv: Ton verzögert; negativ: Ton früher (−10000 bis 10000).", "Positivo: l'audio è ritardato; negativo: è anticipato (da −10000 a 10000).", "Positivo: o som é atrasado; negativo: é adiantado (de −10000 a 10000)."],
"set_sizes": ["Tailles prédéfinies (bouton Taille)", "Preset sizes (Size button)", "Tamaños predefinidos (botón Tamaño)", "Vordefinierte Größen (Größe-Taste)", "Dimensioni predefinite (pulsante Dimensione)", "Tamanhos predefinidos (botão Tamanho)"],
"set_pip_pos": ["Position du PIP", "PiP position", "Posición del PiP", "Position des Bild-im-Bild", "Posizione del PiP", "Posição do PiP"],
"set_pip_size": ["Taille du PIP (% de la largeur de l'image)", "PiP size (% of picture width)", "Tamaño del PiP (% del ancho de la imagen)", "Größe des Bild-im-Bild (% der Bildbreite)", "Dimensione del PiP (% della larghezza dell'immagine)", "Tamanho do PiP (% da largura da imagem)"],
"pip_size_menu": ["Taille de l'encart", "Inset size", "Tamaño del recuadro", "Größe des Bild-im-Bild", "Dimensione del riquadro", "Tamanho do recorte"],
"pip_corner_0": ["En bas à droite", "Bottom right", "Abajo a la derecha", "Unten rechts", "In basso a destra", "Em baixo à direita"],
"pip_corner_1": ["En bas à gauche", "Bottom left", "Abajo a la izquierda", "Unten links", "In basso a sinistra", "Em baixo à esquerda"],
"pip_corner_2": ["En haut à gauche", "Top left", "Arriba a la izquierda", "Oben links", "In alto a sinistra", "Em cima à esquerda"],
"pip_corner_3": ["En haut à droite", "Top right", "Arriba a la derecha", "Oben rechts", "In alto a destra", "Em cima à direita"],
"update_notes": ["Nouveautés", "What's new", "Novedades", "Neuigkeiten", "Novità", "Novidades"],
"size_list": ["liste", "list", "lista", "Liste", "elenco", "lista"],
"badge_tv": ["TV", "TV", "TV", "TV", "TV", "TV"],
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
"deint_labels": [
    ["Désactivé", "Yadif", "Yadif 2x (fluide)", "Bob", "Linéaire", "Mélange"],
    ["Off", "Yadif", "Yadif 2x (smooth)", "Bob", "Linear", "Blend"],
    ["Desactivado", "Yadif", "Yadif 2x (fluido)", "Bob", "Lineal", "Mezcla"],
    ["Aus", "Yadif", "Yadif 2x (flüssig)", "Bob", "Linear", "Mischen"],
    ["Disattivato", "Yadif", "Yadif 2x (fluido)", "Bob", "Lineare", "Miscela"],
    ["Desativado", "Yadif", "Yadif 2x (fluido)", "Bob", "Linear", "Mistura"]],
"aspect_default": [["Par défaut"], ["Default"], ["Predeterminado"], ["Standard"], ["Predefinito"], ["Predefinido"]],
"lang_system": [["Langue du système"], ["System language"], ["Idioma del sistema"], ["Systemsprache"], ["Lingua di sistema"], ["Idioma do sistema"]],
}


def conv(s: str) -> str:
    """Formats Android → Foundation."""
    s = re.sub(r"%(\d+)\$s", r"%\1$@", s)
    s = re.sub(r"%(\d+)\$d", r"%\1$ld", s)
    s = s.replace("%s", "%@").replace("%d", "%ld")
    return s


def esc(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")


def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Resources")
    for li, lang in enumerate(LANGS):
        d = os.path.join(root, lang + ".lproj")
        os.makedirs(d, exist_ok=True)
        out = ["/* Généré par tools/gen_strings.py : modifier la table du script, pas ce fichier. */", ""]
        for table in (S, MAC):
            for k, v in table.items():
                out.append(f'"{k}" = "{esc(conv(v[li]))}";')
        for k, v in PLURALS.items():
            one, other = v[li]
            out.append(f'"{k}_one" = "{esc(conv(one))}";')
            out.append(f'"{k}_other" = "{esc(conv(other))}";')
        for k, v in ARRAYS.items():
            for i, x in enumerate(v[li]):
                out.append(f'"{k}_{i}" = "{esc(conv(x))}";')
        # UTF-8 accepté par Xcode pour les .strings (converti à la compilation)
        with open(os.path.join(d, "Localizable.strings"), "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(out) + "\n")
    print("ok:", len(S) + len(MAC), "textes,", len(LANGS), "langues")


if __name__ == "__main__":
    main()
