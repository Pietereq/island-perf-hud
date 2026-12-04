# Changelog

Wszystkie istotne zmiany w projekcie **Island Performance HUD** są dokumentowane w tym pliku.

---

## [1.2.0] — 2026-12-04

### 🎨 Nowość: ★ Kreator HUD (Drag-and-Drop Builder z podglądem na żywo)
- **Interaktywna lista Drag-and-Drop w Ustawieniach:** chwytaj dowolny element (`≡`) i przeciągaj myszą w górę/w dół ze szmaragdowym wskaźnikiem wstawiania, włączaj/wyłączaj pojedyncze wiersze kliknięciem `[✓]`, dodawaj nowe metryki, **puste odstępy między sekcjami** oraz **własne nagłówki kategorii**.
- **Podgląd wizualny na żywo prosto w oknie Ustawień:** natychmiast widzisz, jak będzie wyglądać Twój HUD z realnymi nazwami Twojego sprzętu (`Ryzen 7 9800X3D`, `RTX 5080`, itd.), kolorami, jednostkami i układem — jeszcze zanim zamkniesz Ustawienia (a jednocześnie zmienia się żywa nakładka na ekranie!).
- **4 tryby nazwy dla każdego elementu z osobna:**
  - `Domyślna` (np. `CPU Temp`, `RAM Usage`, `1% Low`),
  - **`Nazwa podzespołu`** — automatycznie skraca i wstawia wykryty model CPU/GPU (np. `Ryzen 7 9800X3D`, `RTX 5080`, `Core i7-14700K`, `RX 7900 XTX` — po wysłaniu profilu znajomemu samo wyświetli *jego* sprzęt!),
  - `Własna nazwa` — wpisz dowolny tekst aktualizowany na żywo przy każdym znaku,
  - `Ukryj nazwę` — sama wartość + jednostka.
- **Pełna kontrola koloru każdego napisu i każdej wartości:** niezależny wybór koloru nazwy i koloru wartości (`ChooseColor` + 8-kolorowa szybka paleta 1-klik) oraz opcjonalny **dynamiczny kolor wartości** (automatyczna zmiana na bursztyn/czerwień przy wysokich temperaturach lub spadkach FPS).
- **Dowolne układanie wierszy:** każdy element może zaczynać **nowy wiersz** (`↵` — styl czystej listy z wyrównaniem lewo/prawo i jednostkami w indeksie górnym) albo stać **w tej samej linii co poprzedni** (`→` — styl poziomego paska/tabeli).
- **3 gotowe szablony na start + pełny zapis w JSON:**
  - `Szablon: Lista podzespołów` (zgrupowane sekcje CPU / GPU / FPS z odstępami i nazwami podzespołów),
  - `Szablon: Pasek 1-liniowy` (kompaktowy poziomy pasek w pigułce),
  - `Szablon: RTSS + Wykres` (wielowierszowa tabela z wykresem Frametime),
  - Cały układ Kreatora zapisuje się w `config.json` i działa z 1-klik **Eksportem / Importem profilu do schowka (Discord)**.

---

## [1.1.0] — 2026-12-04

### ✨ Nowe funkcje i ulepszenia UX
- **Czytelna tabela Classic RTSS / Afterburner OSD:** dodano wyraźne, subtelne podpisy nad każdą kolumną (`TEMP`, `USE`, `CLOCK`, `POWER`, `FAN`, `VRAM`, `MCLK`, `USED`, `FPS`, `FRAME`, `AVG`, `1% LOW`, `0.1% LOW`, `TIME`, `SESSION`, `BATTERY`, `LIMIT`) wraz z większymi odstępami i subtelnymi separatorami wierszy — koniec z zastanawianiem się, co oznacza kolejna liczba obok siebie! (Możliwość wyłączenia podpisów w Ustawieniach dla purystów).
- **Bezpośrednie przeciąganie myszą (`Alt + LPM przeciągnij`):** ustaw HUD dokładnie w dowolnym punkcie ekranu na dowolnym monitorze z **magnetycznym przyciąganiem (14 px)** do krawędzi i rogów oraz podglądem aktywnej ramki.
- **Tryb „Tylko w grach” (Auto-ukrywanie na pulpicie) + czarna lista procesów:** ETW ignoruje przeglądarki, komunikatory i aplikacje pulpitu (`Chrome`, `Edge`, `Firefox`, `Discord`, `Spotify`, `VS Code`, `Wallpaper Engine`, itp.), więc nie kradną już licznika FPS, a HUD może automatycznie znikać poza grami (bez używania problematycznego `SHQueryUserNotificationState`).
- **Autostart bez okienka UAC (Harmonogram Zadań / Task Scheduler):** opcja w Ustawieniach tworzy zadanie `ONLOGON` z najwyższymi uprawnieniami — dzięki temu **temperatura i pobór mocy (W) CPU z PawnIO** działają automatycznie po każdym restarcie systemu bez ręcznego klikania UAC.
- **Ochrona matryc OLED i tryb HDR:** dodano przełącznik **OLED Pixel-Shift** (niezauważalne przesuwanie o ±2–3 px co kilka minut chroniące przed wypaleniem) oraz suwak **Jasność tekstu (HDR: 35–100%)**.
- **Skala odniesienia na wykresie Frametime:** wybór zakresu osi Y (`Auto`, `0–16.6 ms`, `0–33.3 ms`, `0–50 ms`), linia referencyjna `16.6 ms` / `8.3 ms` oraz etykieta maksymalnej skali w rogu wykresu.
- **Nowe metryki i raportowanie:**
  - `Zegar (HH:MM)`, `Czas sesji gry`, wskaźnik bottlenecka (`GPU-LIM` / `CPU-LIM`) oraz automatycznie wykrywana **Bateria laptopa (%)**.
  - **Szybki raport benchmarku (Discord):** 1 klik z menu zasobnika lub Ustawień kopiuje do schowka podsumowanie `Avg / 1% Low / 0.1% Low / Max GPU & CPU Temp / Avg Watts / Nazwa sprzętu`.
  - **Eksport i import profilu (JSON przez schowek):** dziel się swoją konfiguracją HUD-a ze znajomymi jednym kliknięciem.
  - **Wyłączanie pojedynczych skrótów:** naciśnij `Delete` lub `Backspace` podczas przypisywania skrótu, aby go całkowicie wyłączyć.
- **Odświeżone ciemne Ustawienia Windows 11:** natywne ciemne kontrolki (`DarkMode_Explorer` / `DarkMode_CFD`) oraz autorskie ciemne zakładki i przyciski ze szmaragdowym akcentem.
- **GitHub Actions CI/CD:** dodano workflow `.github/workflows/release.yml` automatycznie budujący pliki `.exe` z sumami kontrolnymi `SHA256SUMS.txt`.

### ⚡ Optymalizacje wydajności i VRR (G-Sync / FreeSync)
- **Zero zbędnych alokacji w pętli renderowania:** pędzle `ID2D1SolidColorBrush` oraz lista monitorów są teraz trzymane w cache’u (odświeżane wyłącznie na `WM_DISPLAYCHANGE`).
- **Ograniczenie sortowania percentyli:** wyliczanie `1% Low` i `0.1% Low` odbywa się co `300 ms` zamiast 60 razy na sekundę w wątku UI.
- **Bezpieczne renderowanie pod G-Sync / FreeSync (VRR):** zmieniono `Present(1, 0)` na `Present(0, 0)` oraz dodano regulację częstotliwości odświeżania HUD (`2 Hz / 5 Hz / 15 Hz / 30 Hz / 60 Hz`) z automatycznym chwilowym przyspieszeniem do 60 Hz wyłącznie podczas przeciągania lub animacji zmiany rozmiaru.

---

## [1.0.0] — 2026-12-03

### 🎉 Pierwsze wydanie
- Natywna nakładka C++20 (`Win32 + Direct2D + DirectComposition + DirectWrite`) bez wstrzykiwania DLL i bez `WinRing0` (100% Riot Vanguard-safe).
- Silnik ETW (`Microsoft-Windows-DXGI / D3D9 / DXGKrnl`) z bieżącym FPS, średnim FPS, 1% Low, 0.1% Low i wykresem Frametime.
- Auto-detekcja GPU (`NVIDIA NVML`, `AMD ADL`, `Intel / DXGI+PDH`) oraz CPU (`CPUID`, taktowanie turbo, wbudowane podpisane moduły `PawnIO AMDFamily17` i `IntelMSR`, `HWiNFO64 Shared Memory`, `ACPI`).
- 6 motywów UI (`Dynamic OLED`, `Frosted Glass`, `Cyber Neon`, `Minimal Stealth`, `Dynamic Island Sync`, `Classic RTSS`), 4 układy, dowolna czcionka systemowa z cyframi tabelarycznymi.
- Wielorozdzielcza ikona `.ico`, ciemny instalator `IslandPerfHud-Setup.exe` z deinstalatorem oraz automatyczne sprawdzanie aktualizacji z GitHub Releases.
