// French, German, Italian and Spanish for the text the recomp adds, FCIP's and SCDA's wording where they had the same
// setting, Call of Duty 2's control names in each language
#include "common/translations.h"

#include <cctype>
#include <cstdint>
#include <unordered_map>

#include "app/app.h"
#include "common/language.h"

namespace cod3 {

namespace {

// French, German, Italian, Spanish
struct Entry {
    std::string_view english;
    std::string_view text[4];
};

constexpr Entry kEntries[] = {
    // pages and sections
    {"SETTINGS", {"PARAMÈTRES", "EINSTELLUNGEN", "IMPOSTAZIONI", "CONFIGURACIÓN"}},
    {"RECOMP SETTINGS",
     {"PARAMÈTRES RECOMP", "RECOMP-EINSTELLUNGEN", "IMPOSTAZIONI RECOMP", "CONFIGURACIÓN DE RECOMP"}},
    {"MOUSE AND KEYBOARD", {"SOURIS ET CLAVIER", "MAUS UND TASTATUR", "MOUSE E TASTIERA", "RATÓN Y TECLADO"}},
    {"EXTENDED CONTROLS",
     {"COMMANDES AVANCÉES", "ERWEITERTE STEUERUNG", "CONTROLLI AVANZATI", "CONTROLES AVANZADOS"}},
    {"DEBUG", {"DÉBOGAGE", "DEBUG", "DEBUG", "DEPURACIÓN"}},
    {"DASHBOARD", {"TABLEAU DE BORD", "DASHBOARD", "DASHBOARD", "PANEL"}},
    {"SERVER", {"SERVEUR", "SERVER", "SERVER", "SERVIDOR"}},
    {"PLAYERS", {"JOUEURS", "SPIELER", "GIOCATORI", "JUGADORES"}},
    {"DISPLAY", {"AFFICHAGE", "ANZEIGE", "VIDEO", "PANTALLA"}},
    {"GRAPHICS", {"GRAPHISMES", "GRAFIK", "GRAFICA", "GRÁFICOS"}},
    {"GENERAL", {"GÉNÉRAL", "ALLGEMEIN", "GENERALE", "GENERAL"}},
    {"SYSTEM LINK", {"LIAISON MULTICONSOLE", "SYSTEM LINK", "SYSTEM LINK", "SYSTEM LINK"}},
    {"INPUT DEVICES", {"PÉRIPHÉRIQUES", "EINGABEGERÄTE", "DISPOSITIVI DI INPUT", "DISPOSITIVOS DE ENTRADA"}},
    {"TEXTURES", {"TEXTURES", "TEXTUREN", "TEXTURE", "TEXTURAS"}},
    {"GYRO", {"GYROSCOPE", "GYROSKOP", "GIROSCOPIO", "GIROSCOPIO"}},
    {"LEVELS", {"NIVEAUX", "LEVELS", "LIVELLI", "NIVELES"}},
    {"OPTIONS", {"OPTIONS", "OPTIONEN", "OPZIONI", "OPCIONES"}},
    {"ACHIEVEMENTS", {"SUCCÈS", "ERFOLGE", "OBIETTIVI", "LOGROS"}},
    {"SINGLE PLAYER", {"SOLO", "EINZELSPIELER", "GIOCATORE SINGOLO", "UN JUGADOR"}},
    {"RESET TO DEFAULT",
     {"RÉTABLIR LES VALEURS PAR DÉFAUT", "STANDARD WIEDERHERSTELLEN", "RIPRISTINA PREDEFINITI",
      "RESTAURAR VALORES PREDETERMINADOS"}},
    {"RESET ACHIEVEMENTS",
     {"RÉINITIALISER LES SUCCÈS", "ERFOLGE ZURÜCKSETZEN", "AZZERA GLI OBIETTIVI", "RESTABLECER LOGROS"}},

    // RECOMP SETTINGS rows
    {"MONITOR", {"ÉCRAN", "MONITOR", "MONITOR", "MONITOR"}},
    {"DISPLAY MODE", {"MODE D'AFFICHAGE", "ANZEIGEMODUS", "MODALITÀ SCHERMO", "MODO DE PANTALLA"}},
    {"RESOLUTION", {"RÉSOLUTION", "AUFLÖSUNG", "RISOLUZIONE", "RESOLUCIÓN"}},
    {"RENDER RESOLUTION",
     {"RÉSOLUTION DE RENDU", "RENDER-AUFLÖSUNG", "RISOLUZIONE DI RENDERING", "RESOLUCIÓN DE RENDERIZADO"}},
    {"VERTICAL SYNC", {"SYNCHRO VERTICALE", "V-SYNC", "SINCRONIA VERTICALE", "SINCRONIZACIÓN VERTICAL"}},
    {"HDR OUTPUT", {"SORTIE HDR", "HDR-AUSGABE", "USCITA HDR", "SALIDA HDR"}},
    {"MAX FRAME RATE",
     {"IMAGES PAR SECONDE MAX.", "MAX. BILDRATE", "FRAME RATE MASSIMO", "FOTOGRAMAS POR SEGUNDO MÁX."}},
    {"FPS COUNTER", {"COMPTEUR D'IPS", "FPS-ANZEIGE", "CONTATORE FPS", "CONTADOR DE FPS"}},
    {"COLOUR BLIND MODE", {"MODE DALTONIEN", "FARBENBLINDMODUS", "MODALITÀ DALTONICI", "MODO DALTÓNICO"}},
    {"HUD SCALE", {"TAILLE DE L'INTERFACE", "HUD-GRÖSSE", "DIMENSIONE HUD", "TAMAÑO DEL HUD"}},
    {"LETTERBOX", {"BANDES NOIRES", "LETTERBOX", "BANDE NERE", "BANDAS NEGRAS"}},
    {"HIT INDICATOR", {"INDICATEUR DE TIRS", "TREFFERANZEIGE", "INDICATORE DEI COLPI", "INDICADOR DE IMPACTOS"}},
    {"RENDERER", {"MOTEUR DE RENDU", "RENDERER", "RENDERER", "RENDERIZADOR"}},
    {"ANTI ALIASING", {"ANTICRÉNELAGE", "KANTENGLÄTTUNG", "ANTI-ALIASING", "ANTIALIASING"}},
    {"SHADER COMPILATION",
     {"COMPILATION DES SHADERS", "SHADER-KOMPILIERUNG", "COMPILAZIONE DEGLI SHADER", "COMPILACIÓN DE SHADERS"}},
    {"ANISOTROPIC FILTERING",
     {"FILTRAGE ANISOTROPE", "ANISOTROPE FILTERUNG", "FILTRO ANISOTROPICO", "FILTRADO ANISOTRÓPICO"}},
    {"AMBIENT OCCLUSION", {"OCCLUSION AMBIANTE", "AMBIENT OCCLUSION", "OCCLUSIONE AMBIENTALE", "OCLUSIÓN AMBIENTAL"}},
    {"DRAW DISTANCE", {"DISTANCE D'AFFICHAGE", "SICHTWEITE", "DISTANZA VISIVA", "DISTANCIA DE DIBUJADO"}},
    {"OBJECTIVE GLOW",
     {"HALO DES OBJECTIFS", "ZIELLEUCHTEN", "BAGLIORE DEGLI OBIETTIVI", "BRILLO DE LOS OBJETIVOS"}},
    {"SHADOWS", {"OMBRES", "SCHATTEN", "OMBRE", "SOMBRAS"}},
    {"NUMBER OF DYNAMIC LIGHTS",
     {"NOMBRE DE LUMIÈRES DYNAMIQUES", "ANZAHL DYNAMISCHER LICHTER", "NUMERO DI LUCI DINAMICHE",
      "NÚMERO DE LUCES DINÁMICAS"}},
    {"SOFTEN SMOKE EDGES",
     {"ADOUCIR LES BORDS DE LA FUMÉE", "RAUCHKANTEN GLÄTTEN", "AMMORBIDISCI I BORDI DEL FUMO",
      "SUAVIZAR BORDES DEL HUMO"}},
    {"NUMBER OF CORPSES", {"NOMBRE DE CADAVRES", "ANZAHL DER LEICHEN", "NUMERO DI CADAVERI", "NÚMERO DE CADÁVERES"}},
    {"GRASS", {"HERBE", "GRAS", "ERBA", "HIERBA"}},
    {"DEPTH OF FIELD", {"PROFONDEUR DE CHAMP", "TIEFENSCHÄRFE", "PROFONDITÀ DI CAMPO", "PROFUNDIDAD DE CAMPO"}},
    {"FIELD OF VIEW", {"CHAMP DE VISION", "SICHTFELD", "CAMPO VISIVO", "CAMPO DE VISIÓN"}},
    {"VIEWMODEL FIELD OF VIEW",
     {"CHAMP DE VISION DE L'ARME", "SICHTFELD DER WAFFE", "CAMPO VISIVO DELL'ARMA", "CAMPO DE VISIÓN DEL ARMA"}},
    {"SHOW BLOOD", {"AFFICHER LE SANG", "BLUT ANZEIGEN", "MOSTRA SANGUE", "MOSTRAR SANGRE"}},
    {"ENABLE CONSOLE", {"ACTIVER LA CONSOLE", "KONSOLE AKTIVIEREN", "ATTIVA CONSOLE", "ACTIVAR CONSOLA"}},
    {"ACHIEVEMENT NOTIFICATION",
     {"NOTIFICATION DES SUCCÈS", "ERFOLGSBENACHRICHTIGUNG", "NOTIFICA DEGLI OBIETTIVI", "NOTIFICACIÓN DE LOGROS"}},
    {"SKIP INTROS", {"PASSER LES INTROS", "INTROS ÜBERSPRINGEN", "SALTA INTRODUZIONE", "SALTAR INTRODUCCIÓN"}},
    {"PAUSE ON FOCUS LOSS",
     {"PAUSE EN ARRIÈRE-PLAN", "PAUSE IM HINTERGRUND", "PAUSA IN BACKGROUND", "PAUSA EN SEGUNDO PLANO"}},
    {"LANGUAGE", {"LANGUE", "SPRACHE", "LINGUA", "IDIOMA"}},
    {"AUDIO OUTPUT", {"SORTIE AUDIO", "AUDIOAUSGABE", "USCITA AUDIO", "SALIDA DE AUDIO"}},
    {"MUSIC VOLUME", {"VOLUME DE LA MUSIQUE", "MUSIKLAUTSTÄRKE", "VOLUME MUSICA", "VOLUMEN DE LA MÚSICA"}},
    {"JOIN IP", {"IP À REJOINDRE", "BEITRITTS-IP", "IP PER UNIRSI", "IP PARA UNIRSE"}},
    {"SERVER NAME", {"NOM DU SERVEUR", "SERVERNAME", "NOME DEL SERVER", "NOMBRE DEL SERVIDOR"}},
    {"PASSWORD", {"MOT DE PASSE", "PASSWORT", "PASSWORD", "CONTRASEÑA"}},
    {"CONNECT", {"SE CONNECTER", "VERBINDEN", "CONNETTI", "CONECTAR"}},
    {"PLAYER", {"JOUEUR", "SPIELER", "GIOCATORE", "JUGADOR"}},
    {"TEXTURE REPLACEMENT",
     {"REMPLACEMENT DES TEXTURES", "TEXTURERSETZUNG", "SOSTITUZIONE DELLE TEXTURE", "REEMPLAZO DE TEXTURAS"}},
    {"TEXTURE DUMPING",
     {"EXTRACTION DES TEXTURES", "TEXTUREXTRAKTION", "ESTRAZIONE DELLE TEXTURE", "EXTRACCIÓN DE TEXTURAS"}},
    {"DUMP FORMAT", {"FORMAT D'EXTRACTION", "EXTRAKTIONSFORMAT", "FORMATO DI ESTRAZIONE", "FORMATO DE EXTRACCIÓN"}},
    {"INVINCIBILITY", {"INVINCIBILITÉ", "UNVERWUNDBARKEIT", "INVINCIBILITÀ", "INVENCIBILIDAD"}},
    {"INFINITE AMMO", {"MUNITIONS INFINIES", "UNENDLICH MUNITION", "MUNIZIONI INFINITE", "MUNICIÓN INFINITA"}},

    // their values
    {"FULLSCREEN", {"PLEIN ÉCRAN", "VOLLBILD", "SCHERMO INTERO", "PANTALLA COMPLETA"}},
    {"BORDERLESS", {"FENÊTRÉ SANS BORDURE", "RANDLOSES FENSTER", "FINESTRA SENZA BORDI", "VENTANA SIN BORDES"}},
    {"WINDOWED", {"FENÊTRÉ", "FENSTER", "FINESTRA", "VENTANA"}},
    {"ON", {"OUI", "EIN", "SÌ", "SÍ"}},
    {"OFF", {"NON", "AUS", "NO", "NO"}},
    {"YES", {"OUI", "JA", "SÌ", "SÍ"}},
    {"NO", {"NON", "NEIN", "NO", "NO"}},
    {"(DEFAULT)", {"(PAR DÉFAUT)", "(STANDARD)", "(PREDEFINITO)", "(POR DEFECTO)"}},
    {"(RESTART)", {"(REDÉMARRAGE)", "(NEUSTART)", "(RIAVVIO)", "(REINICIO)"}},
    {"(NOT SUPPORTED)", {"(NON PRIS EN CHARGE)", "(NICHT UNTERSTÜTZT)", "(NON SUPPORTATO)", "(NO COMPATIBLE)"}},
    {"NOT SUPPORTED", {"NON PRIS EN CHARGE", "NICHT UNTERSTÜTZT", "NON SUPPORTATO", "NO COMPATIBLE"}},
    {"(PRIMARY)", {"(PRINCIPAL)", "(PRIMÄR)", "(PRINCIPALE)", "(PRINCIPAL)"}},
    {"PRIMARY", {"PRINCIPAL", "PRIMÄR", "PRINCIPALE", "PRINCIPAL"}},
    {"(UNPLUGGED)", {"(DÉBRANCHÉ)", "(ENTFERNT)", "(SCOLLEGATO)", "(DESCONECTADO)"}},
    {"REFRESH RATE",
     {"FRÉQUENCE DE RAFRAÎCHISSEMENT", "BILDWIEDERHOLFREQUENZ", "FREQUENZA DI AGGIORNAMENTO",
      "FRECUENCIA DE ACTUALIZACIÓN"}},
    {"UNLIMITED", {"ILLIMITÉ", "UNBEGRENZT", "ILLIMITATO", "ILIMITADO"}},
    {"AUTOMATIC", {"AUTOMATIQUE", "AUTOMATISCH", "AUTOMATICO", "AUTOMÁTICO"}},
    {"ENGLISH", {"ANGLAIS", "ENGLISCH", "INGLESE", "INGLÉS"}},
    {"FRENCH", {"FRANÇAIS", "FRANZÖSISCH", "FRANCESE", "FRANCÉS"}},
    {"GERMAN", {"ALLEMAND", "DEUTSCH", "TEDESCO", "ALEMÁN"}},
    {"ITALIAN", {"ITALIEN", "ITALIENISCH", "ITALIANO", "ITALIANO"}},
    {"SPANISH", {"ESPAGNOL", "SPANISCH", "SPAGNOLO", "ESPAÑOL"}},
    {"2.0 STEREO", {"2.0 STÉRÉO", "2.0 STEREO", "2.0 STEREO", "2.0 ESTÉREO"}},
    {"5.1 SURROUND", {"5.1 SURROUND", "5.1 SURROUND", "5.1 SURROUND", "5.1 ENVOLVENTE"}},
    {"PROTANOPIA", {"PROTANOPIE", "PROTANOPIE", "PROTANOPIA", "PROTANOPÍA"}},
    {"DEUTERANOPIA", {"DEUTÉRANOPIE", "DEUTERANOPIE", "DEUTERANOPIA", "DEUTERANOPÍA"}},
    {"TRITANOPIA", {"TRITANOPIE", "TRITANOPIE", "TRITANOPIA", "TRITANOPÍA"}},
    {"CONSOLE", {"CONSOLE", "KONSOLE", "CONSOLE", "CONSOLA"}},
    {"LOADING SCREENS",
     {"ÉCRANS DE CHARGEMENT", "LADEBILDSCHIRME", "SCHERMATE DI CARICAMENTO", "PANTALLAS DE CARGA"}},
    {"ASYNC", {"ASYNCHRONE", "ASYNCHRON", "ASINCRONA", "ASÍNCRONA"}},
    {"EVERYTHING", {"TOUT", "ALLES", "TUTTO", "TODO"}},
    {"LOW", {"FAIBLE", "NIEDRIG", "BASSO", "BAJO"}},
    {"NORMAL", {"NORMAL", "NORMAL", "NORMALE", "NORMAL"}},
    {"HIGH", {"ÉLEVÉ", "HOCH", "ALTO", "ALTO"}},
    {"TINY", {"MINUSCULE", "WINZIG", "MINUSCOLO", "DIMINUTO"}},
    {"SMALL", {"PETIT", "KLEIN", "PICCOLO", "PEQUEÑO"}},
    {"MEDIUM", {"MOYEN", "MITTEL", "MEDIO", "MEDIO"}},
    {"LARGE", {"GRAND", "GROSS", "GRANDE", "GRANDE"}},
    {"INSANE", {"DÉMENTIEL", "WAHNSINNIG", "FOLLE", "DEMENCIAL"}},
    {"KEYBOARD", {"CLAVIER", "TASTATUR", "TASTIERA", "TECLADO"}},
    {"CONTROLLER", {"MANETTE", "CONTROLLER", "CONTROLLER", "MANDO"}},
    {"NOT CONNECTED", {"NON CONNECTÉ", "NICHT VERBUNDEN", "NON COLLEGATO", "NO CONECTADO"}},
    {"YAW", {"LACET", "GIEREN", "IMBARDATA", "GUIÑADA"}},
    {"ROLL", {"ROULIS", "ROLLEN", "ROLLIO", "ALABEO"}},
    {"WORLD", {"MONDE", "WELT", "MONDO", "MUNDO"}},
    {"NONE", {"AUCUN", "KEINE", "NESSUNO", "NINGUNO"}},
    {"TOUCHPAD", {"PAVÉ TACTILE", "TOUCHPAD", "TOUCHPAD", "PANEL TÁCTIL"}},
    {"MISC", {"DIVERS", "SONSTIGE", "VARIE", "VARIOS"}},
    {"RIGHT PADDLE", {"PALETTE DROITE", "PADDLE RECHTS", "PALETTA DESTRA", "PALANCA DERECHA"}},
    {"LEFT PADDLE", {"PALETTE GAUCHE", "PADDLE LINKS", "PALETTA SINISTRA", "PALANCA IZQUIERDA"}},
    {"OFF WHILE HELD",
     {"DÉSACTIVÉ SI MAINTENU", "AUS BEIM HALTEN", "DISATTIVATO SE TENUTO PREMUTO", "DESACTIVADO AL MANTENER"}},
    {"ON WHILE HELD", {"ACTIVÉ SI MAINTENU", "EIN BEIM HALTEN", "ATTIVATO SE TENUTO PREMUTO", "ACTIVADO AL MANTENER"}},
    {"TOGGLE", {"BASCULER", "UMSCHALTEN", "ALTERNA", "ALTERNAR"}},
    {"START", {"DÉMARRER", "STARTEN", "AVVIA", "INICIAR"}},
    {"KEEP STILL", {"NE BOUGEZ PAS", "NICHT BEWEGEN", "NON MUOVERE", "NO LO MUEVAS"}},
    {"NO GYRO FOUND",
     {"AUCUN GYROSCOPE DÉTECTÉ", "KEIN GYROSKOP GEFUNDEN", "NESSUN GIROSCOPIO RILEVATO", "NO SE DETECTA GIROSCOPIO"}},
    {"UNLOCKED", {"DÉBLOQUÉ", "FREIGESCHALTET", "SBLOCCATO", "DESBLOQUEADO"}},
    {"LOCKED", {"VERROUILLÉ", "GESPERRT", "BLOCCATO", "BLOQUEADO"}},

    // MOUSE AND KEYBOARD and EXTENDED CONTROLS rows
    {"Invert Mouse", {"Inverser la souris", "Maus invertieren", "Inverti mouse", "Invertir ratón"}},
    {"Free Look", {"Vue libre", "Freie Sicht", "Visuale libera", "Vista libre"}},
    {"Smooth Mouse", {"Lisser la souris", "Mausglättung", "Mouse fluido", "Suavizar ratón"}},
    {"Mouse Sensitivity",
     {"Sensibilité de la souris", "Mausempfindlichkeit", "Sensibilità del mouse", "Sensibilidad del ratón"}},
    {"VIBRATION STRENGTH",
     {"INTENSITÉ DES VIBRATIONS", "VIBRATIONSSTÄRKE", "INTENSITÀ VIBRAZIONE", "INTENSIDAD DE LA VIBRACIÓN"}},
    {"LOOK ACCELERATION",
     {"ACCÉLÉRATION DE LA VUE", "BLICKBESCHLEUNIGUNG", "ACCELERAZIONE DELLA VISUALE", "ACELERACIÓN DE LA VISTA"}},
    {"GYRO AIMING", {"VISÉE GYROSCOPIQUE", "GYRO-ZIELEN", "MIRA GIROSCOPICA", "APUNTADO CON GIROSCOPIO"}},
    {"GYRO SENSITIVITY",
     {"SENSIBILITÉ DU GYROSCOPE", "GYRO-EMPFINDLICHKEIT", "SENSIBILITÀ DEL GIROSCOPIO", "SENSIBILIDAD DEL GIROSCOPIO"}},
    {"GYRO AXIS", {"AXE DU GYROSCOPE", "GYRO-ACHSE", "ASSE DEL GIROSCOPIO", "EJE DEL GIROSCOPIO"}},
    {"GYRO BUTTON", {"BOUTON DU GYROSCOPE", "GYRO-TASTE", "PULSANTE DEL GIROSCOPIO", "BOTÓN DEL GIROSCOPIO"}},
    {"GYRO BUTTON MODE",
     {"MODE DU BOUTON DU GYROSCOPE", "GYRO-TASTENMODUS", "MODALITÀ PULSANTE DEL GIROSCOPIO",
      "MODO DEL BOTÓN DEL GIROSCOPIO"}},
    {"CALIBRATE GYRO",
     {"CALIBRER LE GYROSCOPE", "GYRO KALIBRIEREN", "CALIBRA IL GIROSCOPIO", "CALIBRAR EL GIROSCOPIO"}},
    {"PRESS A KEY", {"APPUYEZ SUR UNE TOUCHE", "TASTE DRÜCKEN", "PREMI UN TASTO", "PULSA UNA TECLA"}},
    {"Unbound", {"Non assigné", "Nicht belegt", "Non assegnato", "Sin asignar"}},

    // the controls, Call of Duty 2's categories and actions
    {"Look", {"Regarder", "Umsehen", "Visuale", "Mirar"}},
    {"Move", {"Se déplacer", "Bewegen", "Movimento", "Moverse"}},
    {"Shoot", {"Tirer", "Schießen", "Sparare", "Disparar"}},
    {"Interact", {"Interagir", "Interagieren", "Interagisci", "Interactuar"}},
    {"Look Up", {"Regarder en haut", "Nach oben sehen", "Guarda in alto", "Mirar arriba"}},
    {"Look Down", {"Regarder en bas", "Nach unten sehen", "Guarda in basso", "Mirar abajo"}},
    {"Mouse Look", {"Vue souris", "Mausblick", "Visuale con il mouse", "Vista con ratón"}},
    {"Center View", {"Centrer la vue", "Ansicht zentrieren", "Centra la visuale", "Centrar vista"}},
    {"Forward", {"Avancer", "Vorwärts", "Avanti", "Avanzar"}},
    {"Backpedal", {"Reculer", "Rückwärts", "Indietro", "Retroceder"}},
    {"Move Left", {"Pas à gauche", "Nach links", "Muovi a sinistra", "Moverse a la izquierda"}},
    {"Move Right", {"Pas à droite", "Nach rechts", "Muovi a destra", "Moverse a la derecha"}},
    {"Lean Left", {"Se pencher à gauche", "Nach links lehnen", "Sporgiti a sinistra", "Asomarse a la izquierda"}},
    {"Lean Right", {"Se pencher à droite", "Nach rechts lehnen", "Sporgiti a destra", "Asomarse a la derecha"}},
    {"Stand/Jump", {"Debout/Sauter", "Aufstehen/Springen", "In piedi/Salta", "Levantarse/Saltar"}},
    {"Go to Crouch", {"S'accroupir", "Ducken", "Accovacciati", "Agacharse"}},
    {"Go to Prone", {"S'allonger", "Hinlegen", "Sdraiati", "Tumbarse"}},
    {"Jump/Stance Up", {"Sauter/Se relever", "Springen/Aufrichten", "Salta/Alzati", "Saltar/Levantarse"}},
    {"Stance Down", {"Se baisser", "Tiefer gehen", "Abbassati", "Bajar postura"}},
    {"Stance Up", {"Se relever", "Aufrichten", "Alzati", "Subir postura"}},
    {"Toggle Crouch", {"Accroupi (bascule)", "Ducken umschalten", "Accovacciati (alterna)", "Alternar agachado"}},
    {"Toggle Prone", {"Allongé (bascule)", "Hinlegen umschalten", "Sdraiati (alterna)", "Alternar tumbado"}},
    {"Crouch", {"Accroupi", "Ducken", "Accovacciato", "Agachado"}},
    {"Prone", {"Allongé", "Liegen", "Sdraiato", "Tumbado"}},
    {"Turn Left", {"Tourner à gauche", "Links drehen", "Gira a sinistra", "Girar a la izquierda"}},
    {"Turn Right", {"Tourner à droite", "Rechts drehen", "Gira a destra", "Girar a la derecha"}},
    {"Strafe", {"Pas de côté", "Seitwärts", "Spostamento laterale", "Desplazamiento lateral"}},
    {"Sprint", {"Sprint", "Sprint", "Scatto", "Esprint"}},
    {"Attack", {"Attaquer", "Angreifen", "Attacca", "Atacar"}},
    {"Toggle Aim Down the Sight", {"Viser (bascule)", "Zielen umschalten", "Mira (alterna)", "Alternar apuntar"}},
    {"Aim Down the Sight", {"Viser", "Zielen", "Mira", "Apuntar"}},
    {"Switch Weapon", {"Changer d'arme", "Waffe wechseln", "Cambia arma", "Cambiar arma"}},
    {"Reload Weapon", {"Recharger", "Nachladen", "Ricarica", "Recargar"}},
    {"Throw Frag Grenade", {"Lancer une grenade", "Splittergranate werfen", "Lancia una granata", "Lanzar granada"}},
    {"Throw Smoke Grenade",
     {"Lancer un fumigène", "Rauchgranate werfen", "Lancia un fumogeno", "Lanzar granada de humo"}},
    {"Class Ability", {"Capacité de classe", "Klassenfähigkeit", "Abilità di classe", "Habilidad de clase"}},
    {"Binoculars", {"Jumelles", "Fernglas", "Binocolo", "Prismáticos"}},
    {"Melee/Steady Sniper Rifle",
     {"Corps à corps/Stabiliser le fusil", "Nahkampf/Gewehr ruhig halten", "Corpo a corpo/Stabilizza il fucile",
      "Cuerpo a cuerpo/Estabilizar rifle"}},
    {"Melee Attack", {"Corps à corps", "Nahkampf", "Corpo a corpo", "Cuerpo a cuerpo"}},
    {"Steady Sniper Rifle",
     {"Stabiliser le fusil", "Gewehr ruhig halten", "Stabilizza il fucile", "Estabilizar rifle"}},
    {"Show Objectives/Scores", {"Objectifs/Scores", "Ziele/Punkte", "Obiettivi/Punteggi", "Objetivos/Puntuaciones"}},
    {"Use", {"Utiliser", "Benutzen", "Usa", "Usar"}},
    {"Console", {"Console", "Konsole", "Console", "Consola"}},
    {"Screenshot", {"Capture d'écran", "Screenshot", "Screenshot", "Captura de pantalla"}},

    // key names
    {"Mouse", {"Souris", "Maus", "Mouse", "Ratón"}},
    {"Left Mouse", {"Souris gauche", "Linke Maustaste", "Mouse sinistro", "Ratón izquierdo"}},
    {"Right Mouse", {"Souris droite", "Rechte Maustaste", "Mouse destro", "Ratón derecho"}},
    {"Middle Mouse", {"Souris milieu", "Mittlere Maustaste", "Mouse centrale", "Ratón central"}},
    {"Wheel Up", {"Molette haut", "Mausrad hoch", "Rotella su", "Rueda arriba"}},
    {"Wheel Down", {"Molette bas", "Mausrad runter", "Rotella giù", "Rueda abajo"}},
    {"Enter", {"Entrée", "Eingabe", "Invio", "Intro"}},
    {"Escape", {"Échap", "Esc", "Esc", "Esc"}},
    {"Space", {"Espace", "Leertaste", "Spazio", "Espacio"}},
    {"Backspace", {"Retour arrière", "Rücktaste", "Backspace", "Retroceso"}},
    {"Shift", {"Maj", "Umschalt", "Maiusc", "Mayús"}},
    {"Ctrl", {"Ctrl", "Strg", "Ctrl", "Ctrl"}},
    {"Caps Lock", {"Verr. Maj", "Feststell", "Bloc Maiusc", "Bloq Mayús"}},
    {"Up Arrow", {"Flèche haut", "Pfeil hoch", "Freccia su", "Flecha arriba"}},
    {"Down Arrow", {"Flèche bas", "Pfeil runter", "Freccia giù", "Flecha abajo"}},
    {"Left Arrow", {"Flèche gauche", "Pfeil links", "Freccia sinistra", "Flecha izquierda"}},
    {"Right Arrow", {"Flèche droite", "Pfeil rechts", "Freccia destra", "Flecha derecha"}},
    {"Arrow Keys", {"Flèches", "Pfeiltasten", "Frecce", "Flechas"}},
    {"Del", {"Suppr", "Entf", "Canc", "Supr"}},
    {"Ins", {"Inser", "Einfg", "Ins", "Insert"}},
    {"Home", {"Origine", "Pos1", "Home", "Inicio"}},
    {"End", {"Fin", "Ende", "Fine", "Fin"}},
    {"Page Up", {"Page préc.", "Bild auf", "Pag su", "Re Pág"}},
    {"Page Down", {"Page suiv.", "Bild ab", "Pag giù", "Av Pág"}},
    {"Num Lock", {"Verr. Num", "Num", "Bloc Num", "Bloq Num"}},

    // the F10 panel's own
    {"Back", {"Retour", "Zurück", "Indietro", "Atrás"}},
    {"Defaults", {"Par défaut", "Standard", "Predefiniti", "Por defecto"}},
    {"Apply", {"Appliquer", "Übernehmen", "Applica", "Aplicar"}},
    {"Yes", {"Oui", "Ja", "Sì", "Sí"}},
    {"No", {"Non", "Nein", "No", "No"}},
    {"Set Default Controls",
     {"Commandes par défaut", "Standardsteuerung", "Comandi predefiniti", "Controles predeterminados"}},
    {"Press a key", {"Appuyez sur une touche", "Taste drücken", "Premi un tasto", "Pulsa una tecla"}},
    {"Each setting will be restored to its default value. Are you sure?",
     {"Chaque paramètre retrouvera sa valeur par défaut. Continuer ?",
      "Jede Einstellung wird auf ihren Standardwert zurückgesetzt. Sind Sie sicher?",
      "Ogni impostazione tornerà al valore predefinito. Sei sicuro?",
      "Cada ajuste volverá a su valor predeterminado. ¿Seguro?"}},
    {"Your controls are now set to their original default values.",
     {"Vos commandes ont retrouvé leurs valeurs d'origine.",
      "Ihre Steuerung ist jetzt wieder auf die ursprünglichen Standardwerte gesetzt.",
      "I comandi sono ora impostati sui valori predefiniti originali.",
      "Tus controles vuelven a tener sus valores predeterminados originales."}},
    {"Up and Down select, Left and Right change, Escape closes",
     {"Haut et Bas pour choisir, Gauche et Droite pour modifier, Échap pour fermer",
      "Auf und Ab wählen, Links und Rechts ändern, Esc schließt",
      "Su e Giù per scegliere, Sinistra e Destra per cambiare, Esc per chiudere",
      "Arriba y Abajo para elegir, Izquierda y Derecha para cambiar, Esc para cerrar"}},
    {"Press a key or mouse button to bind, Escape cancels",
     {"Appuyez sur une touche ou un bouton de souris, Échap pour annuler",
      "Taste oder Maustaste zum Belegen drücken, Esc bricht ab",
      "Premi un tasto o un pulsante del mouse da assegnare, Esc annulla",
      "Pulsa una tecla o un botón del ratón para asignarlo, Esc cancela"}},
    {"Right click or Delete clears the key",
     {"Clic droit ou Suppr pour effacer la touche", "Rechtsklick oder Entf löscht die Taste",
      "Clic destro o Canc per cancellare il tasto", "Clic derecho o Supr para borrar la tecla"}},
    {"Players who type the same server name and password meet",
     {"Les joueurs qui saisissent le même nom de serveur et mot de passe se retrouvent",
      "Spieler mit gleichem Servernamen und Passwort treffen sich",
      "I giocatori che inseriscono lo stesso nome del server e password si incontrano",
      "Los jugadores que escriben el mismo nombre de servidor y contraseña se encuentran"}},
    {"Enter loads a level, Left and Right change, Escape closes",
     {"Entrée charge un niveau, Gauche et Droite pour modifier, Échap pour fermer",
      "Eingabe lädt ein Level, Links und Rechts ändern, Esc schließt",
      "Invio carica un livello, Sinistra e Destra per cambiare, Esc per chiudere",
      "Intro carga un nivel, Izquierda y Derecha para cambiar, Esc para cerrar"}},
    {"Levels load from the main menu on, not at the title screen",
     {"Les niveaux se chargent à partir du menu principal, pas depuis l'écran titre",
      "Levels werden ab dem Hauptmenü geladen, nicht im Titelbildschirm",
      "I livelli si caricano dal menu principale in poi, non dalla schermata del titolo",
      "Los niveles se cargan desde el menú principal, no en la pantalla de título"}},

    // the game's menus
    {"Configure display, graphics and other PC options.",
     {"Configurez l'affichage, les graphismes et les autres options PC.",
      "Anzeige, Grafik und andere PC-Optionen einstellen.",
      "Configura video, grafica e altre opzioni PC.",
      "Configura la pantalla, los gráficos y otras opciones de PC."}},
    {"Configure mouse options and key bindings.",
     {"Configurez les options de la souris et les touches.", "Mausoptionen und Tastenbelegung einstellen.",
      "Configura le opzioni del mouse e i tasti.", "Configura las opciones del ratón y las teclas."}},
    {"Configure vibration and gyro aiming.",
     {"Configurez les vibrations et la visée gyroscopique.", "Vibration und Gyro-Zielen einstellen.",
      "Configura la vibrazione e la mira giroscopica.", "Configura la vibración y el apuntado con giroscopio."}},
    {"Press a key or mouse button. Escape cancels, Backspace clears.",
     {"Appuyez sur une touche ou un bouton de souris. Échap pour annuler, Retour arrière pour effacer.",
      "Taste oder Maustaste drücken. Esc bricht ab, Rücktaste löscht.",
      "Premi un tasto o un pulsante del mouse. Esc annulla, Backspace cancella.",
      "Pulsa una tecla o un botón del ratón. Esc cancela, Retroceso borra."}},
    {"Press Enter or A to apply.",
     {"Appuyez sur Entrée ou A pour appliquer.", "Eingabe oder A zum Übernehmen drücken.",
      "Premi Invio o A per applicare.", "Pulsa Intro o A para aplicar."}},
    {"Press Enter or A to change.",
     {"Appuyez sur Entrée ou A pour modifier.", "Eingabe oder A zum Ändern drücken.",
      "Premi Invio o A per cambiare.", "Pulsa Intro o A para cambiar."}},
    {"Every achievement will be locked again. Are you sure?",
     {"Tous les succès seront de nouveau verrouillés. Continuer ?",
      "Alle Erfolge werden wieder gesperrt. Sind Sie sicher?",
      "Tutti gli obiettivi verranno bloccati di nuovo. Sei sicuro?",
      "Todos los logros volverán a bloquearse. ¿Seguro?"}},
    {"QUIT", {"QUITTER", "BEENDEN", "ESCI", "SALIR"}},
    {"Are you sure you want to quit?",
     {"Voulez-vous vraiment quitter ?", "Möchten Sie das Spiel wirklich beenden?", "Vuoi davvero uscire?",
      "¿Seguro que quieres salir?"}},
    {"ACHIEVEMENT UNLOCKED", {"SUCCÈS DÉBLOQUÉ", "ERFOLG FREIGESCHALTET", "OBIETTIVO SBLOCCATO", "LOGRO DESBLOQUEADO"}},
};

// the entry's column for the language the game booted with, -1 for English
int Column() {
    switch (app::BootLanguage()) {
        case app::kFrench: return 0;
        case app::kGerman: return 1;
        case app::kItalian: return 2;
        case app::kSpanish: return 3;
        default: return -1;
    }
}

std::string Upper(std::string_view text) {
    std::string out(text);
    for (char& c : out) c = char(std::toupper(uint8_t(c)));
    return out;
}

// by the English in capitals
const std::unordered_map<std::string, const Entry*>& Entries() {
    static const auto entries = [] {
        std::unordered_map<std::string, const Entry*> map;
        for (const Entry& e : kEntries) map.emplace(Upper(e.english), &e);
        return map;
    }();
    return entries;
}

bool WordChar(char c) { return std::isalnum(uint8_t(c)) || c == '_'; }

// the longest phrase with an entry from i, which must start a word; nullptr when none
const Entry* EntryAt(std::string_view text, size_t i, size_t& end) {
    if (i && WordChar(text[i - 1])) return nullptr;
    for (end = text.size(); end > i; end--) {
        if (end < text.size() && WordChar(text[end])) continue;
        auto it = Entries().find(Upper(text.substr(i, end - i)));
        if (it != Entries().end()) return it->second;
    }
    return nullptr;
}

bool HasLowercase(std::string_view text) {
    for (char c : text)
        if (std::islower(uint8_t(c))) return true;
    return false;
}

// capitals of the two byte letters à to þ too, which are U+00C0 below them
std::string UpperUtf8(std::string_view text) {
    std::string out = Upper(text);
    for (size_t i = 0; i + 1 < out.size(); i++) {
        auto lead = uint8_t(out[i]);
        auto next = uint8_t(out[i + 1]);
        if (lead == 0xC3 && next >= 0xA0 && next <= 0xBE && next != 0xB7) out[i + 1] = char(next - 0x20);
    }
    return out;
}

}  // namespace

std::string Translate(std::string_view english) {
    static const int column = Column();
    if (column < 0) return std::string(english);
    std::string out;
    for (size_t i = 0; i < english.size();) {
        size_t end = i;
        const Entry* found = EntryAt(english, i, end);
        if (!found) {
            out += english[i++];
            continue;
        }
        std::string_view words = found->text[column];
        out += HasLowercase(english.substr(i, end - i)) ? std::string(words) : UpperUtf8(words);
        i = end;
    }
    return out;
}

std::string GameWords(std::string_view english) { return Latin1(Translate(english)); }

}  // namespace cod3
