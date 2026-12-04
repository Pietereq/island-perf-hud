<div align="center">

<img src="docs/banner.svg" alt="Island Performance HUD Banner" width="100%" />

<br/>

[![Windows 10/11 x64](https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-0078D6?style=for-the-badge&logo=windows11&logoColor=white)](https://github.com/Pietereq/island-perf-hud/releases/latest)
[![C++20 Direct2D](https://img.shields.io/badge/C%2B%2B20-Direct2D%20%2F%20DirectComposition-34D399?style=for-the-badge&logo=cplusplus&logoColor=white)](src/ui/overlay_window.cpp)
[![Riot Vanguard Safe](https://img.shields.io/badge/Anti--Cheat-Riot%20Vanguard%20Safe-10B981?style=for-the-badge&logo=shield&logoColor=white)](#-bezpieczeństwo-anti-cheat-i-architektura)
[![Latest Release](https://img.shields.io/github/v/release/Pietereq/island-perf-hud?style=for-the-badge&color=38BDF8&label=Pobierz)](https://github.com/Pietereq/island-perf-hud/releases/latest)
[![License: MIT](https://img.shields.io/badge/License-MIT-A78BFA?style=for-the-badge)](LICENSE)

<h3>
  <a href="https://github.com/Pietereq/island-perf-hud/releases/latest">⬇️ Pobierz Instalator (IslandPerfHud-Setup.exe)</a>
  &nbsp;•&nbsp;
  <a href="https://github.com/Pietereq/island-perf-hud/releases/latest">📦 Wersja przenośna (Portable .exe)</a>
</h3>

</div>

---

**Island Performance HUD** to ultralekki, nowoczesny i w pełni personalizowalny HUD wydajności dla Windows 11/10, napisany w czystym **C++20 (Win32 + Direct2D + DirectComposition)** bez Electrona, WebView2 ani ciężkich runtime’ów.

Został zaprojektowany jako estetyczna alternatywa dla MSI Afterburner / RivaTuner — oferuje zarówno nowoczesny wygląd pigułki **Dynamic Island**, jak i klasyczny układ **Classic RTSS / Afterburner OSD**, przy zachowaniu **100% zgodności z Riot Vanguard** (zero wstrzykiwania DLL, zero blokowanego `WinRing0`).

---

## ✨ Prezentacja stylów i układów

<p align="center">
  <img src="docs/themes-showcase.svg" alt="Prezentacja motywów i układów Island Performance HUD" width="100%" />
</p>

| Funkcja | Opis |
| :--- | :--- |
| 🛠️ **★ Kreator HUD (Drag & Drop)** | Przeciągaj kolejność metryk myszą w Ustawieniach z **podglądem na żywo**, dodawaj **odstępy i kategorie**, łącz w jedną linię lub osobne wiersze, ustawiaj **nazwę podzespołu** (np. `Ryzen 7 9800X3D`, `RTX 5080`), własny tekst i osobne kolory każdego napisu i wartości! |
| 🎨 **6 motywów UI + 5 układów** | `Dynamic OLED`, `Frosted Glass`, `Cyber Neon`, `Minimal Stealth`, `Dynamic Island Sync`, **`Classic RTSS (Afterburner)`** oraz **`Kreator (Własny układ)`** |
| 🔤 **Dowolne czcionki + HDR/OLED** | Pełny wybór czcionek Windows + **cyfry tabelaryczne (`tnum`)**, ochrona **OLED Pixel-Shift** oraz suwak **jasności HDR** |
| ⚡ **Przyjazny dla G-Sync / FreeSync** | Konfigurowalne odświeżanie HUD (`2–60 Hz`), `Present(0, 0)`, cache pędzli D2D i sortowanie percentyli co 300 ms — niemal zerowy narzut CPU/GPU |
| 🎮 **Tryb „Tylko w grach” + Drag** | Przeciąganie myszą **`Alt + LPM`** z magnetycznym przyciąganiem, automatyczne ukrywanie na pulpicie i czarna lista przeglądarek/Discorda |
| 🔍 **Auto-detekcja + Benchmark** | Auto-wykrywanie GPU (**NVML / AMD ADL / DXGI**) i CPU (**Ryzen / Intel + PawnIO / HWiNFO / ACPI**), **autostart bez UAC** oraz 1-klik eksport benchmarku na Discorda |
| 🔄 **Auto-aktualizacje z GitHuba** | Automatycznie powiadamia w zasobniku o nowej wersji na GitHub Releases i pobiera instalator jednym kliknięciem |

Zobacz pełną listę zmian w **[CHANGELOG.md](CHANGELOG.md)**.

---

## 📊 Obsługiwane metryki (każda z osobna ON/OFF)

* **Klatki i płynność (ETW):** `FPS`, `Średnie FPS (Avg)`, **`1% Low`**, **`0.1% Low`**, `Frametime (ms)`, **wykres Frametime na żywo**, nazwa aktywnej gry.
* **Karta graficzna (GPU):** `Temperatura (°C)`, `Hotspot (°C)`, `Obciążenie (%)`, `Taktowanie rdzenia (MHz)`, `Taktowanie pamięci VRAM (MHz)`, `Pobór mocy (W)`, `Pamięć VRAM (GB / MB)`, `Wentylator (%)`.
* **Procesor i pamięć (CPU / RAM):** `Temperatura CPU (°C)`, `Obciążenie CPU (%)`, `Realne taktowanie turbo (MHz)`, `Pobór mocy CPU (W)`, `Pamięć RAM (GB / MB)`.

---

## 🛡️ Bezpieczeństwo Anti-Cheat i Architektura

<p align="center">
  <img src="docs/architecture.svg" alt="Architektura bezpieczna dla Anti-Cheat" width="100%" />
</p>

* **Zero DLL Injection:** nakładka działa jako zewnętrzne, przezroczyste dla kliknięć okno `DirectComposition` (`WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE`) — idealne do gier w trybie **Borderless Windowed** i **Okno** (standard w Windows 11 DX12/Vulkan).
* **Zero `WinRing0`:** odczyt temperatur i poboru mocy CPU korzysta z bezpiecznej, kaskadowej auto-detekcji:
  1. **PawnIO** (podpisany cyfrowo WHQL następca WinRing0, akceptowany przez Riot Vanguard — wbudowane oficjalne moduły `AMDFamily17` dla Ryzen Zen 1–5 oraz `IntelMSR` dla Intel Core),
  2. **HWiNFO64 Shared Memory** (pasywny odczyt, jeśli działa w tle),
  3. **Windows ACPI Thermal Zone** (fallback bez sterowników).
* **Zero low-level hooków klawiatury:** globalne skróty działają wyłącznie przez standardowe Win32 `RegisterHotKey`.

---

## ⌨️ Sterowanie i skróty klawiszowe

Wszystkie skróty możesz dowolnie zmienić w oknie Ustawień (zakładka **Skróty i System**):

| Skrót / Akcja | Działanie |
| :--- | :--- |
| **`Alt + LPM` (przeciągnij)** | Swobodne przesuwanie HUD-a myszą z przyciąganiem do krawędzi i rogów |
| **`Alt + LPM` (klik)** | Otwiera ciemne okno Ustawień Windows 11 (z podglądem na żywo) |
| **`Alt + PPM` na pigułce** | Otwiera menu kontekstowe prosto przy HUD-zie |
| **`Alt + F8`** | Otwiera okno Ustawień z dowolnego miejsca |
| **`Alt + F9`** | Pokaż / Ukryj HUD |
| **`Alt + F10`** | Przełącz tryb (`Mini-pigułka` ↔ `Rozszerzony`) |
| **`Alt + F11`** | Przełącz pozycję na ekranie (6 punktów zakotwiczenia) |
| **`Alt + F12`** | Resetuj statystyki sesji (`Avg` / `1% Low` / `0.1% Low`) |
| **LPM / PPM na ikonie w trayu** | Ustawienia / Menu szybkiego dostępu (motywy, aktualizacje, tryb Admin) |

---

## 🚀 Instalacja i wskazówki dla znajomych

1. Pobierz **[IslandPerfHud-Setup.exe](https://github.com/Pietereq/island-perf-hud/releases/latest)** z zakładki *Releases* (instalator utworzy skrót na Pulpicie i w Menu Start z ikoną aplikacji, opcjonalny autostart oraz wpis deinstalatora w Ustawieniach Windows).
2. Alternatywnie pobierz przenośny **`IslandPerfHud-Portable.exe`** — wystarczy uruchomić (ustawienia zapisują się w `config.json` obok pliku).
3. **FPS / 1% Low bez praw administratora:** jeśli ETW pokaże brak uprawnień, dodaj swoje konto Windows jednorazowo do wbudowanej grupy *Performance Log Users* (albo kliknij PPM na ikonę w zasobniku → *Uruchom jako Administrator*).
4. **Temperatura i pobór mocy (W) procesora CPU:** zainstaluj podpisany sterownik [PawnIO](https://pawnio.eu/) (i uruchom HUD jako Administrator z menu zasobnika) lub zostaw w tle HWiNFO64 (*Sensors-only*).

---

## 🛠️ Kompilacja ze źródeł

Wymagany kompilator `llvm-mingw` (`clang++` C++20 + `windres`):

```powershell
.\build.ps1
```

Skrypt wygeneruje oba gotowe, statycznie zlinkowane pliki w folderze `build\`:
- `build\IslandPerfHud.exe` — samodzielna wersja przenośna z zaszytą ikoną,
- `build\IslandPerfHud-Setup.exe` — kompletny instalator z wbudowaną aplikacją, deinstalatorem i sprawdzaniem aktualizacji.

---

## 📄 Licencja

Projekt udostępniany na licencji **MIT** ([LICENSE](LICENSE)).  
Wbudowane binarne moduły PawnIO (`AMDFamily17` i `IntelMSR`) pochodzą z oficjalnego projektu [namazso/PawnIO.Modules](https://github.com/namazso/PawnIO.Modules) (licencja LGPL-2.1).
