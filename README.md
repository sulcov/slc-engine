# SLC Engine

Vlastní 3D herní engine s editorem scén (podobně jako Unity), napsaný od nuly v C++ a OpenGL 3.3 bez cizích knihoven.

## Editor

- **Přidat objekt:** krychle, koule, válec, jehlan, rampa, start hráče, krystal, láva, cíl
- **Hierarchie:** seznam všech objektů ve scéně, kliknutím objekt vybereš
- **Vlastnosti:** název, tvar, pozice, rotace, měřítko, barva, pevný (kolize), viditelný, svítí, šachovnice, chování
- **Gizmo:** šipkami v okně posouváš, otáčíš a měníš velikost objektů (s přichytáváním)
- **Zpět/Dopředu**, duplikace, mazání
- **Uložit/Načíst** scénu do souboru `.slc`
- **Prostředí:** den/noc, mlha
- **Hrát (F5):** spustí scénu jako hru z vlastního pohledu, Esc tě vrátí do editoru

## Ovládání editoru

| Klávesa | Akce |
|---|---|
| Pravé tlačítko + WASD | Létání kamerou |
| Q / E | Dolů / nahoru |
| Kolečko | Přiblížit |
| Prostřední tlačítko | Posun pohledu |
| Klik | Vybrat objekt |
| Tažení za šipky | Úprava objektu |
| W / E / R | Posun / rotace / měřítko |
| Delete | Smazat |
| Ctrl+D | Duplikovat |
| Ctrl+Z / Ctrl+Y | Zpět / dopředu |
| Ctrl+S | Uložit |
| F | Najet kamerou na objekt |
| F5 | Hrát, Esc = zpět do editoru |

## Spuštění jen hry

`SLCEngine.exe --play mapa.slc` spustí scénu rovnou jako hru, bez editoru.

## Jak získat .exe

**Přes GitHub:** nahraj celou složku do repozitáře. GitHub ji sám sestaví (`.github/workflows/build.yml`). Hotový `SLCEngine.exe` najdeš v záložce **Actions**, v posledním běhu, v sekci **Artifacts**.

**Na vlastním PC:** nainstaluj Visual Studio Community s volbou „Desktop development with C++“ (nebo MinGW-w64) a spusť `build.bat`.

## Struktura

| Soubor | Co dělá |
|---|---|
| `src/platform*` | Okno, klávesnice, myš (Windows a Linux) |
| `src/gl.*` | Vlastní načítání OpenGL |
| `src/kmath.h` | Vektory a matice |
| `src/renderer.*` | Vykreslování 3D, nebe, písmo |
| `src/ui.*` | Vlastní UI editoru (tlačítka, pole, posuvníky) |
| `src/scene.*` | Objekty, ukládání a načítání scén |
| `src/player.*` | Fyzika hráče |
| `src/editor.*` | Editor a režim hraní |
| `src/main.cpp` | Vstupní bod |

Grafická karta musí umět OpenGL 3.3.
