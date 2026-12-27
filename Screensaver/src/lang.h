// SPDX-License-Identifier: GPL-3.0-or-later
// Texts of the notifications. The words of the menu are in menu_lang.js. Corrections from native speakers are welcome.
#pragma once
#include <string>

enum Language { EN, DE, ES, PT, FR, IT, PL, TR, LanguageCount };
inline const char *const language_codes[LanguageCount] = {"en", "de", "es", "pt", "fr", "it", "pl", "tr"};
inline int find_language(const std::string &code) { for (int i = 0; i < LanguageCount; i++) if (code == language_codes[i]) return i; return -1; }
inline int console_language(int id) { // what sceSystemServiceParamGetInt(1) says
    switch (id) {
    case 4: return DE;
    case 3: case 20: return ES; // Spain, Latin America
    case 7: case 17: return PT; // Portugal, Brazil
    case 2: case 22: return FR; // France, Canada
    case 5: return IT;
    case 16: return PL;
    case 19: return TR;
    default: return EN;
    }
}
enum Saying { Name, After, Off, Open, NotStarted, NoSupport, Restarted, CannotDraw, Copied, SayingCount };
inline const char *const sayings[SayingCount][LanguageCount] = {
    {"Screensaver", "Bildschirmschoner", "Salvapantallas", "Protetor de tela", "Économiseur d’écran", "Salvaschermo", "Wygaszacz ekranu", "Ekran koruyucu"},
    {"Starts after %s min without input", "Geht nach %s Min. ohne Eingabe an", "Se activa tras %s min sin actividad", "Inicia após %s min sem uso", "Démarre après %s min d’inactivité", "Parte dopo %s min di inattività",
     "Włącza się po %s min bezczynności", "%s dk işlem yapılmazsa başlar"},
    {"Turned off", "Ausgeschaltet", "Desactivado", "Desativado", "Désactivé", "Disattivato", "Wyłączony", "Kapalı"},
    {"Settings", "Einstellungen", "Ajustes", "Configurações", "Réglages", "Impostazioni", "Ustawienia", "Ayarlar"},
    {"Could not start", "Konnte nicht starten", "No se pudo iniciar", "Não foi possível iniciar", "Impossible de démarrer", "Impossibile avviare", "Nie udało się uruchomić", "Başlatılamadı"},
    {"Not supported on this system software", "Auf dieser Systemsoftware nicht möglich", "No compatible con este software del sistema", "Não compatível com este software do sistema", "Non pris en charge par ce logiciel système",
     "Non supportato da questo software di sistema", "Brak obsługi tej wersji oprogramowania", "Bu sistem yazılımında desteklenmiyor"},
    {"Stopped: the PS5 interface restarted", "Beendet: Die Oberfläche der PS5 ist neu gestartet", "Detenido: la interfaz de la PS5 se reinició", "Encerrado: a interface do PS5 reiniciou", "Arrêté : l’interface de la PS5 a redémarré",
     "Interrotto: l’interfaccia della PS5 si è riavviata", "Zatrzymano: interfejs PS5 uruchomił się ponownie", "Durduruldu: PS5 arayüzü yeniden başladı"},
    {"Stopped: drawing does not work", "Beendet: Zeichnen klappt nicht", "Detenido: no se puede dibujar", "Encerrado: não é possível desenhar", "Arrêté : l’affichage ne fonctionne pas", "Interrotto: impossibile disegnare",
     "Zatrzymano: nie można rysować", "Durduruldu: çizim çalışmıyor"},
    {"Themes copied from the USB stick: %d", "Themes vom USB-Stick kopiert: %d", "Temas copiados de la memoria USB: %d", "Temas copiados do pendrive: %d", "Thèmes copiés depuis la clé USB : %d", "Temi copiati dalla chiavetta USB: %d",
     "Motywy skopiowane z pamięci USB: %d", "USB bellekten kopyalanan tema: %d"},
};
