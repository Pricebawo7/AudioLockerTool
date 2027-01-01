// Alle sichtbaren Texte. Neue Sprache: hier eine Zeile ergänzen und enum Language in core.h erweitern.
#include "core.h"

namespace hushlid {
namespace {

struct Entry {
    const char* code;
    const wchar_t* name;   // Name in der eigenen Sprache, für die Auswahlliste
    Strings texts;
};

// Reihenfolge wie enum Language. Felder wie in struct Strings.
constexpr Entry kLanguages[] = {
    {"de", L"Deutsch",
     {L"Deckel auf die Lautstärke", L"Ausgabe", L"Eingabe (Mikrofon)", L"Limiter an", L"Maximum", L"Aktuell: ",
      L"Kein Gerät", L"Nicht verbunden", L"Aus", L"Pausiert", L"Limit greift", L"Überwacht", L" (nicht verbunden)",
      L"Minimiert im Tray starten", L"Mit Windows starten",
      L"Öffnen", L"Limiter pausieren", L"Limiter aktivieren", L"Beenden", L" (pausiert)",
      L"Läuft im Infobereich weiter. Beenden über Rechtsklick auf das Symbol.",
      L"Spitzen dämpfen", L"Ab Pegel", L"Dämpft Spitze"}},
    {"en", L"English",
     {L"Put a lid on your volume", L"Output", L"Input (microphone)", L"Limiter on", L"Maximum", L"Current: ",
      L"No device", L"Not connected", L"Off", L"Paused", L"Limiting", L"Watching", L" (not connected)",
      L"Start minimized to tray", L"Start with Windows",
      L"Open", L"Pause limiter", L"Resume limiter", L"Quit", L" (paused)",
      L"Still running in the tray. Right-click the icon to quit.",
      L"Tame loud peaks", L"Threshold", L"Taming peak"}},
    {"es", L"Español",
     {L"Ponle un tope al volumen", L"Salida", L"Entrada (micrófono)", L"Limitador activo", L"Máximo", L"Actual: ",
      L"Sin dispositivo", L"No conectado", L"Desactivado", L"En pausa", L"Limitando", L"Vigilando", L" (no conectado)",
      L"Iniciar minimizado en la bandeja", L"Iniciar con Windows",
      L"Abrir", L"Pausar limitador", L"Reanudar limitador", L"Salir", L" (en pausa)",
      L"Sigue activo en la bandeja. Haz clic derecho en el icono para salir.",
      L"Atenuar picos", L"Umbral", L"Atenuando pico"}},
    {"fr", L"Français",
     {L"Un couvercle sur le volume", L"Sortie", L"Entrée (microphone)", L"Limiteur activé", L"Maximum", L"Actuel : ",
      L"Aucun périphérique", L"Non connecté", L"Désactivé", L"En pause", L"Limitation active", L"Surveillance",
      L" (non connecté)",
      L"Démarrer réduit dans la zone de notification", L"Démarrer avec Windows",
      L"Ouvrir", L"Suspendre le limiteur", L"Réactiver le limiteur", L"Quitter", L" (en pause)",
      L"Toujours actif dans la zone de notification. Clic droit sur l’icône pour quitter.",
      L"Atténuer les pics", L"Seuil", L"Pic atténué"}},
    {"it", L"Italiano",
     {L"Un tetto al volume", L"Uscita", L"Ingresso (microfono)", L"Limitatore attivo", L"Massimo", L"Attuale: ",
      L"Nessun dispositivo", L"Non collegato", L"Disattivato", L"In pausa", L"Limite attivo", L"Monitoraggio",
      L" (non collegato)",
      L"Avvia ridotto nell’area di notifica", L"Avvia con Windows",
      L"Apri", L"Sospendi limitatore", L"Riattiva limitatore", L"Esci", L" (in pausa)",
      L"Continua nell’area di notifica. Clic destro sull’icona per uscire.",
      L"Smorza i picchi", L"Soglia", L"Picco smorzato"}},
    {"pl", L"Polski",
     {L"Pokrywka na głośność", L"Wyjście", L"Wejście (mikrofon)", L"Ogranicznik wł.", L"Maksimum", L"Teraz: ",
      L"Brak urządzenia", L"Niepodłączone", L"Wyłączony", L"Wstrzymany", L"Ogranicza", L"Czuwa", L" (niepodłączone)",
      L"Uruchamiaj zminimalizowany w zasobniku", L"Uruchamiaj z systemem Windows",
      L"Otwórz", L"Wstrzymaj ogranicznik", L"Wznów ogranicznik", L"Zakończ", L" (wstrzymany)",
      L"Działa w zasobniku. Aby zakończyć, kliknij ikonę prawym przyciskiem.",
      L"Tłum szczyty", L"Próg", L"Tłumi szczyt"}},
    {"tr", L"Türkçe",
     {L"Sesinize bir kapak", L"Çıkış", L"Giriş (mikrofon)", L"Sınırlayıcı açık", L"En fazla", L"Şu an: ",
      L"Aygıt yok", L"Bağlı değil", L"Kapalı", L"Duraklatıldı", L"Sınırlıyor", L"İzliyor", L" (bağlı değil)",
      L"Bildirim alanında küçültülmüş başlat", L"Windows ile başlat",
      L"Aç", L"Sınırlayıcıyı duraklat", L"Sınırlayıcıyı sürdür", L"Çık", L" (duraklatıldı)",
      L"Bildirim alanında çalışmaya devam ediyor. Çıkmak için simgeye sağ tıklayın.",
      L"Ani sesleri bastır", L"Eşik", L"Bastırıyor"}},
    {"ru", L"Русский",
     {L"Потолок для громкости", L"Вывод", L"Ввод (микрофон)", L"Ограничивать", L"Максимум", L"Сейчас: ",
      L"Нет устройства", L"Не подключено", L"Выключено", L"Пауза", L"Ограничивает", L"Следит", L" (не подключено)",
      L"Запускать свёрнутым в трей", L"Запускать вместе с Windows",
      L"Открыть", L"Приостановить ограничитель", L"Возобновить ограничитель", L"Выход", L" (пауза)",
      L"Программа работает в трее. Чтобы выйти, щёлкните значок правой кнопкой.",
      L"Гасить пики", L"Порог", L"Гасит пик"}},
    {"uk", L"Українська",
     {L"Стеля для гучності", L"Вивід", L"Ввід (мікрофон)", L"Обмежувати", L"Максимум", L"Зараз: ",
      L"Немає пристрою", L"Не підключено", L"Вимкнено", L"Пауза", L"Обмежує", L"Стежить", L" (не підключено)",
      L"Запускати згорнутим у трей", L"Запускати разом із Windows",
      L"Відкрити", L"Призупинити обмежувач", L"Відновити обмежувач", L"Вийти", L" (пауза)",
      L"Програма працює в треї. Щоб вийти, клацніть значок правою кнопкою.",
      L"Гасити піки", L"Поріг", L"Гасить пік"}},
    {"ja", L"日本語",
     {L"音量にふたを", L"出力", L"入力（マイク）", L"制限する", L"最大", L"現在: ",
      L"デバイスなし", L"未接続", L"オフ", L"一時停止中", L"制限中", L"監視中", L"（未接続）",
      L"トレイに最小化して起動", L"Windows と同時に起動",
      L"開く", L"制限を一時停止", L"制限を再開", L"終了", L"（一時停止中）",
      L"通知領域で動作を続けます。終了するにはアイコンを右クリックしてください。",
      L"ピークを抑える", L"しきい値", L"抑制中"}},
    {"zh", L"中文",
     {L"给音量盖上盖子", L"输出", L"输入（麦克风）", L"启用限制", L"上限", L"当前: ",
      L"无设备", L"未连接", L"已关闭", L"已暂停", L"正在限制", L"监控中", L"（未连接）",
      L"启动时最小化到托盘", L"随 Windows 启动",
      L"打开", L"暂停限制", L"恢复限制", L"退出", L"（已暂停）",
      L"程序仍在托盘中运行。右键单击图标即可退出。",
      L"压低峰值", L"阈值", L"正在压低"}},
    {"ko", L"한국어",
     {L"볼륨에 뚜껑을", L"출력", L"입력(마이크)", L"제한 사용", L"최대", L"현재: ",
      L"장치 없음", L"연결 안 됨", L"꺼짐", L"일시 중지됨", L"제한 중", L"감시 중", L" (연결 안 됨)",
      L"트레이에 최소화하여 시작", L"Windows 시작 시 실행",
      L"열기", L"제한 일시 중지", L"제한 다시 시작", L"종료", L" (일시 중지됨)",
      L"트레이에서 계속 실행 중입니다. 종료하려면 아이콘을 마우스 오른쪽 버튼으로 클릭하세요.",
      L"피크 낮추기", L"기준값", L"피크 낮춤"}},
};

static_assert(sizeof(kLanguages) / sizeof(kLanguages[0]) == kLanguageCount);

const Entry& EntryOf(Language language) { return kLanguages[static_cast<int>(language)]; }

}  // namespace

const Strings& TextsFor(Language language) { return EntryOf(language).texts; }
const char* LanguageCode(Language language) { return EntryOf(language).code; }
const wchar_t* LanguageName(Language language) { return EntryOf(language).name; }

bool IsLanguageCode(const std::string& code) {
    for (const Entry& entry : kLanguages)
        if (code == entry.code) return true;
    return false;
}

Language ResolveLanguage(const std::string& setting, const std::string& windowsCode) {
    for (const std::string* wanted : {&setting, &windowsCode})
        for (int i = 0; i < kLanguageCount; i++)
            if (*wanted == kLanguages[i].code) return static_cast<Language>(i);
    return Language::English;
}

}  // namespace hushlid
