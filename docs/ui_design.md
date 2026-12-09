# A UI továbbfejlesztése: tervdokumentum (játékok először)

Tervdokumentum, 2026-12-08. A kérdés: hogyan lesz az R3DSR UI-jából olyan eszköz, ami egy kész videójáték
menüihez és HUD-jához elég, később pedig alkalmazásokhoz is.

**Röviden:** a UI ne rajzoljon közvetlenül, hanem rajzparancsok listáját állítsa elő, amit egy backend (elsőként
az R3DSR) rajzol ki. Erre épülnek sorban: UTF-8 és cserélhető fontok, elrendezés, gamepad-navigáció
képernyőkkel, képek és skinek, végül HUD-elemek és animációk. Minden fázis után a meglévő demók működnek, és a
tesztek zöldek. Külön repóba akkor költözik, amikor már R3DSR nélkül is fordul és az API stabil (6. fázis).

**Állapot:** a 0. fázis (parancslista), az 1. fázis (szöveg), a 2. fázis (elrendezés), a 3. fázis (menük
gamepaddal), a 4. fázis (képek és skinek) és az 5. fázis (HUD és élet) kész, a 6. terv.
A 12. fejezet nyitott kérdéseit az adott fázis előtt kell eldönteni.

## 1. Cél és hatókör

**Játékokhoz (ez a terv):**

- főmenü, beállítások, szünet menü, megerősítő ablak, gamepaddal végig vezérelhetően;
- HUD: életerő- és egyéb sávok, ikon számlálóval, értesítések, felirat körvonallal;
- magyar (és más latin betűs) szöveg ékezetekkel;
- bármilyen felbontáson olvasható, TV-n is (biztonsági sáv a kép szélén).

**Később, alkalmazásokhoz (nem része ennek a tervnek, de az architektúra ne zárja ki):** szövegbevitel kurzorral
és kijelöléssel, vágólap, táblázat, fa nézet, menüsor, DPI-skálázás.

**Nem cél:** jobbról balra írás, összetett írásrendszerek (arab, dévanágari), TrueType-renderelés futás közben,
retained-mode widgetfa, saját szálkezelés.

## 2. Mi van most

`r3dsr_ui.h/.c` (kb. 290 sor) és `r3dsr_font.h` (5x8-as bitmap font, ASCII 32–126):

- immediate-mode: a widgeteket minden frame-ben meg kell hívni, és azonnal válaszolnak;
- panel (cím, automatikus magasság), címke, gomb, jelölőnégyzet, csúszka, folyamatjelző, elválasztó, szabad
  szöveg árnyékkal;
- egér és billentyű/gamepad: fel/le lépteti a fókuszt a hívási sorrendben, `activate` megnyom, balra/jobbra
  állít;
- az azonosító a címke hash-e, `##` utótaggal megkülönböztethető;
- nem foglal memóriát, nincs globális állapot.

A korlátok, amik játékhoz kevesek:

| Korlát | Miért gond játékban |
|---|---|
| Csak ASCII, fix szélességű 5x8 font | „Beállítások”, „Kilépés” `?`-lel jelenik meg; a kis font nagy felbontáson olvashatatlan |
| A UI közvetlenül `r3_fill_rect`-et hív | Nem rajzolható más rendererrel, nem vágható, nem tesztelhető rajzolás nélkül |
| Egy oszlop, widgetek egymás alatt | Nincs sor, rács, igazítás, horgony a képernyő sarkaihoz |
| Fókusz csak fel/le, hívási sorrendben | Rácsos menü (pl. pályaválasztó) nem navigálható 2D-ben |
| Nincs képernyő-verem, modális ablak, fül | A „Vissza” gomb és a „Biztosan kilépsz?” kézzel szerelendő |
| Nincs kép, ikon, skin | Egy játék saját kinézetet akar, nem a beépített színeket |
| Nincs animáció | A menü merevnek hat |
| Az R3DSR-ben nincs 2D képrajzoló függvény | Ikonhoz és skinhez kell egy (lásd 6. fejezet) |

A UI-t most négy program használja: az R3DSR `win32_demo` és `examples/showcase`, a P3DSR `demo`, és az A3DSR
`win32_demo/showcase`. Ezeket minden fázis után át kell vinni az új API-ra.

## 3. Alapelvek

Ugyanazok, mint a három könyvtárban eddig:

1. **C99, függőség nélkül.** A UI magja csak a libc-t használja.
2. **A hívó adja a memóriát.** A parancslista, az állapottáblák és a font a hívó tömbjeiben vannak. A UI nem
   foglal; ha valami betelik, azt jelzi (számláló az `r3_ui_stats`-ban), nem ír túl.
3. **Immediate mode marad.** Ami frame-ek között megmarad (fókusz, görgetési pozíció, animációk), az kis, rögzített
   méretű táblákban van ID szerint.
4. **Determinisztikus.** Ugyanaz a bemenet és ugyanaz a `dt` ugyanazt a parancslistát adja, minden gépen. Ez a
   replayeknél és a teszteknél is számít.
5. **Nincs globális állapot.** Két UI két szálon egymástól függetlenül futhat.
6. **Rendereren kívüli mag.** A mag nem tud az R3DSR-ről; az R3DSR csak egy backend.

## 4. Architektúra

```
  játék ──input, dt──▶ UI mag ──▶ parancslista ──▶ backend ──▶ képpuffer
                       (ID, elrendezés,            (R3DSR: r3_fill_rect,
                        fókusz, widgetek)           r3_draw_image, sávonként)
                          │
                          └──▶ eseménylista ──▶ játék (hangok: A3DSR)
```

### 4.1 Rajzparancsok

A 0. fázisban elkészült forma (`r3dsr_ui.h`):

```c
typedef enum { R3_UI_RECT, R3_UI_GLYPHS, R3_UI_IMAGE } r3_ui_command_type;

typedef struct {
    uint8_t type, alpha, scale, reserved;
    uint16_t color, reserved2;  /* RGB565, mint mindenhol; IMAGE: a tint */
    int32_t x, y, w, h;         /* RECT: téglalap. GLYPHS: kezdőpont, és w = az x, amin karakter nem léphet át.
                                   IMAGE: ahová nyúlik */
    uint32_t text, length;      /* GLYPHS: a karakterek helye a szövegpufferben */
    int32_t clip_top, clip_bottom; /* GLYPHS, IMAGE: a rajzolható sorok (3. fázis: a lista doboza) */
    const r3_ui_font *font;     /* GLYPHS */
    const r3_texture *texture;  /* IMAGE (4. fázis): a textúra sx, sy, sw x sh texele */
    int32_t sx, sy, sw, sh;
} r3_ui_command;
```

- A koordináták 32 bitesek: a HUD-szöveg messze a képen kívül is kezdődhet, és a 16 bit ott csonkítana.
- A lista és a szövegpuffer a hívó tömbje (`r3_ui_record`). Egy tipikus menü 200–400 parancs.
- Ha a lista vagy a szövegpuffer betelik, a további parancsok elmaradnak, és a `dropped_commands` nő. Semmi nem
  íródik a tömbök mögé.
- **Vágás (3. fázis):** `CLIP` parancs helyett parancsonként. A `RECT` már a rögzítéskor a vágott téglalap, a
  `GLYPHS` magával viszi a rajzolható sorokat. Így egy elmaradt parancs (betelt lista) nem ronthatja el a
  többi vágását, és a sávok bármelyik parancsot önmagában rajzolhatják.
- **`IMAGE` (4. fázis):** kép vagy egy része, téglalapra nyújtva, színezve (6. fejezet). A 9-szeletes keret a
  magban bomlik legfeljebb 9 `IMAGE` parancsra, így a backendnek nem kell ismernie. Később jöhet: `LINE`
  (fókuszkeret, aláhúzás).

### 4.2 Az R3DSR backend

```c
void r3_ui_render(r3_context *ctx, const r3_ui *ui); /* a parancslista kirajzolása */
```

- A `RECT` és a `LINE` a meglévő `r3_fill_rect` és `r3_draw_line_2d` függvényekre megy.
- Az `IMAGE` egy új R3DSR-függvényre (6. fejezet).
- A `GLYPHS` a font képéből rajzol `IMAGE`-ként vagy közvetlen pixelírással.
- A sávok (`r3_set_band`) ingyen működnek: minden szál ugyanazt a parancslistát rajzolja a saját sávjába. A
  rögzítés nélkül ez nem megy, mert a widgetek hívása a bemenetet is feldolgozza, így egy frame-ben csak egyszer
  futhat. A sávok kontextusai ugyanabból a `blend_phase`-ből induljanak, ahogy a 3D rajzolásnál is.

### 4.3 Átmenet a mostani API-ról

A mostani függvények neve és viselkedése nem változott. Két mód van:

- **Azonnali rajzolás (alapértelmezés).** Amíg nincs lista megadva, minden widget azonnal rajzol, pontosan úgy,
  mint eddig. A négy mostani felhasználónak semmit nem kell változtatnia.
- **Rögzítés.** Az `r3_ui_record(ui, commands, capacity, text, text_capacity)` után a widgetek parancsokat írnak.
  Egy frame rögzítése az `r3_ui_begin`-nel indul, és az `r3_ui_end` nem rajzol: a frame-et az
  `r3_ui_render(ctx, ui)` rajzolja ki, akár sávonként többször. Az `r3_ui_record(ui, NULL, 0, NULL, 0)` visszavált
  az azonnali rajzolásra.

**Elfogadási teszt** (`tests/test_ui.c`, `test_recording`): ugyanaz a menü azonnal rajzolva, rögzítve és egyben
kirajzolva, valamint rögzítve és két sávban kirajzolva bájtra ugyanazt a képet adja. A túl kicsi listák esetén a
`dropped_commands` nő, és a tömbök mögötti őrbájtok érintetlenek. A régi képernyőképek és a többi teszt
változatlanul zöld. Ezután a változások már lehetnek törők (0.x verzió), de mindig a négy felhasználó
átvitelével együtt.

## 5. Fontok és szöveg

Az 1. fázisban elkészült (`r3dsr_ui.h`, `r3dsr_font.h`, `tools/font_art.py`, `tools/make_font.py`,
`tests/test_text.c`).

### 5.1 UTF-8

- Minden szöveg UTF-8. A hibás bájt U+FFFD lesz, és a dekóder egy bájtot lép. Hibás bájt a magányos
  folytatóbájt, a túl hosszú forma, a surrogate, az U+10FFFF fölötti érték és a csonka sorozat. A dekóder sosem
  olvas a megadott hosszon túl. Nyilvános függvény: `r3_ui_utf8_next(text, length, &i)`.
- A `printf`-es függvények egy 1024 bájtos veremtömbbe formáznak (`R3_UI_FORMAT_BYTES`), a régi 256 helyett.
  Ha a szöveg nem fér el, a vágás nem vág félbe karaktert. A terv szerint a hívó szövegpuffere lett volna a határ,
  de azonnali rajzolásnál nincs ilyen puffer, ezért maradt a rögzített méret.

### 5.2 Fontformátum

```c
typedef struct {
    uint32_t codepoint;
    uint32_t bitmap;        /* a sorai kezdete a font bitképében, bájtban */
    uint8_t width, height;  /* a tinta mérete fontpixelben; szóköznél 0 */
    int8_t x, y;            /* a tinta bal felső sarka: x a tollhegytől, y a sor tetejétől */
    uint8_t advance;        /* ennyit lép a toll */
    uint8_t reserved;
} r3_ui_glyph;

typedef struct {
    const r3_ui_glyph *glyphs; int glyph_count; /* kódpont szerint rendezve: bináris keresés, ASCII-n közvetlen */
    const uint8_t *bitmap;     /* 1 bit pixelenként; minden sor új bájton kezdődik */
    int line_height, baseline;
    uint32_t fallback;         /* ami nincs meg, és a hibás UTF-8 helyett ez rajzolódik ('?') */
} r3_ui_font;
```

- **Bitkép, nem textúra.** Pixelfontokhoz az 1 bit elég, és nem kell hozzá az `r3_draw_image` (4. fázis).
  Simított, 8 bites fontot akkor érdemes felvenni, ha egy játéknak kell.
- **Változó szélesség,** de a számjegyek egyforma szélesek, így egy számláló nem ugrál. Kerning nincs.
- **Egész számú nagyítás:** az `r3_ui_init` és az `r3_ui_text_style` `scale`-je egy fontpixelt ekkora négyzetté
  nagyít.
- **Két beépített font**, saját rajzok a `tools/font_art.py`-ban:
  - `r3_ui_font_small`: 7 pixeles nagybetűk, 11 pixeles sor; ez az alapértelmezés;
  - `r3_ui_font_large`: 8 pixeles nagybetűk, 15 pixeles sor; címekhez és nagy felbontáshoz.

  Mindkettőben megvan az ASCII, a Latin-1, a Latin Extended-A, a „ ” ‚ ‘ ’ – — … • € ‹ ›. Az ékezetes
  betűket a generátor rakja össze az alapbetűből és a jelből, a Unicode-felbontás szerint. Kézzel rajzolt, ami
  nem bontható (Æ, Ø, Ł, Đ, ß, Œ…), és ahol a jel máshol áll (ď ľ ť aposztrófja, ģ).
- **A sor a nagybetűk ékezeteit is tartalmazza.** Ezért a kis font sora 9-ről 11 pixelre, a widgetek sora 13-ról
  15-re nőtt. Ez a 0.x változat egyetlen látható törése; az `r3_ui_line_height`-ből számoló felhasználók
  maguktól igazodnak.
- **Saját font:** a `tools/make_font.py --ttf font.ttf --size 16 --name my_font` egy TrueType vagy OpenType fontot
  egy méretre, simítás nélkül raszterizál (Pillow-val), és fejlécet ír `static const r3_ui_font my_font`-tal.
  Ami a fontból hiányzik, az kimarad, és a fallback rajzolódik helyette. BDF-et nem olvas. A font licencét a
  játéknak kell rendeznie.

### 5.3 Szöveg rajzolása

- `r3_ui_print(ui, x, y, &style, format, ...)`, ahol az `r3_ui_text_style` mezői: font, méret, szín, él
  (`R3_UI_PLAIN`, `_SHADOW`, `_OUTLINE`) és színe, igazítás (`R3_UI_LEFT`, `_CENTER`, `_RIGHT`) és szélesség.
  A csupa nulla stílus is érvényes.
- Ha a szélesség 0, az igazítás az x-hez képest történik (középre: x a közép, jobbra: x a jobb szél). Ha a
  szélesség nagyobb, a sorok szóhatáron törnek. Szón belül csak akkor törnek, ha az az egy szó szélesebb. A
  törésnél a szóközök elmaradnak.
- A `
` új sort kezd. Az `r3_ui_text` a régi formájában megmaradt: balra igazít, a stílus árnyékával.
- Az `r3_ui_text_size` a szélességet (a legszélesebb sor utolsó tintájáig) és a magasságot (sorok × sormagasság)
  adja, az él nélkül.
- Egy `GLYPHS` parancs egy sor. A körvonal a sor 8 eltolt példánya, az árnyék 1. Ezek a szövegpufferben egy
  másolaton osztoznak, így a körvonal nem kilencszerezi a szöveget.
- A backend közvetlen pixelírással rajzolja a betűket, nem `r3_fill_rect`-tel, így a szöveg nem lépteti a
  `blend_phase`-t.
- **Elfogadási teszt** (`tests/test_text.c`): a „Beállítások”, a „Kilépés” és a „Hangerő: 80%” mindkét fontban,
  1× és 2× méretben minden karakterével megvan, és a mért méret egyezik a kirajzolttal. A teszt mellett ellenőrzi
  még:
  - a dekódert hibás bájtokkal;
  - mindkét font lefedettségét;
  - az ékezetek helyét;
  - a tördelést, az igazítást, a körvonalat és az árnyékot;
  - hogy 60 véletlen szöveg azonnal rajzolva és rögzítve ugyanazt a képet adja.

## 6. Képek és skinek

**Új R3DSR-függvény** (a backendhez kell, de önmagában is hasznos):

```c
/* A texture egy téglalapja (sx, sy, sw, sh texelben) a képernyő téglalapjára (x, y, w, h) nyújtva, legközelebbi
   texellel, a textúra alphájával és tint színezéssel; mélységteszt nélkül, mint az r3_fill_rect. */
void r3_draw_image(r3_context *ctx, const r3_texture *texture, int sx, int sy, int sw, int sh,
                   int x, int y, int w, int h, uint16_t tint, uint8_t alpha);
```

- **Kép widget:** `r3_ui_image(ui, &icon, w, h)`; gombon ikon és szöveg (`r3_ui_button_icon`).
- **9-szeletes keret:** egy kép és a négy margó; a sarkok nem nyúlnak, az oldalak és a közép igen. Panel, gomb és
  csúszka háttere is lehet ilyen.
- **Skin = stílus + képek:** az `r3_ui_style` kap opcionális képeket állapotonként (alap, kiemelt, megnyomott,
  fókuszált, tiltott). Ha nincs kép, marad a mostani színes téglalap, így a beépített kinézet változatlan.
- **Gombikonok gamepadhoz** („A: Kiválaszt, B: Vissza”): a játék adja a képeket, a UI kirajzolja a képernyő
  alján (5. fázis).

*A 4. fázisban elkészült így:*

- **`r3_draw_image`** (`r3dsr.h`): legközelebbi texel, az i-edik pixel a közepe alatti texelt olvassa
  (`sx + (2i+1)·sw / 2w`, egész aritmetikával, osztás nélkül a sorban). A forrás körbeér a textúrán (sw, sh
  legfeljebb 2^24), a cél bármekkora lehet (32 bites koordináták, a képen kívüli rész számítás nélkül kimarad).
  A tint csatornánként szoroz (0xFFFF: változatlan), a textúra alphája és a hívásé összeszorzódik, a félig
  átlátszó pixeleket ugyanaz a dither kerekíti, mint az `r3_fill_rect`-et; a `blend_phase` is ugyanúgy lép.
  Sávokra osztva ugyanazt a képet adja.
- **Kép:** `r3_ui_picture { texture, x, y, w, h }`, egy textúra (atlasz) egy része. Mérete a UI-ban 0-nál a
  texelek száma × skála; ha csak az egyik méret 0, az arány megmarad. `r3_ui_image` a panel sorába teszi (a
  `label_align` szerint, ha keskenyebb), `r3_ui_draw_picture` bárhová.
- **Ikonos gomb:** `r3_ui_button_icon(ui, &icon, label)`: az ikon, `padding` köz, a felirat, együtt középen; a
  gomb magasabb, ha az ikon az. Ikon vagy felirat el is maradhat.
- **9-szeletes keret:** `r3_ui_frame { picture, left, top, right, bottom }` texelben. A sarkok texelenként
  skála × skála pixelek, az oldalak egy irányban, a közép mindkettőben nyúlik. Ha a keret kisebb a sarkainál,
  azok arányosan osztoznak a helyen. `r3_ui_draw_frame` bárhová rajzol egyet.
- **Skin:** `style.skin` egy `r3_ui_skin`-re mutat: `panel` (saját szegéllyel, a körvonal helyett; ha a bal,
  a jobb vagy az alsó széle szélesebb a paddingnél, a tartalom azon belül marad), `title`,
  `widget`, `widget_hot`, `widget_held`, `selected` (a választott fül, az aláhúzás helyett), `fill` (csúszka,
  folyamatjelző, a lista sávja), `focus` (a fókuszkeret helyett; a közepét nem rajzolja, a widget átlátszik), és
  a `check` kép (a pipa, a négyzet közepén). Ami üres (nincs textúrája), marad színes; `skin = NULL` bájtra
  ugyanazt rajzolja, mint előtte. Tiltott állapot nincs, mert tiltott widget sincs még.
- **Listában** a képek is a lista dobozának soraiba vágva rajzolódnak (a parancs `clip_top`, `clip_bottom`
  mezője), a sávok rajzolása ugyanazt adja, mint az egyben.
- **Teszt:** `tests/test_images.c`: az `r3_draw_image` minden pixele a tőle függetlenül kiszámolt texellel
  szemben (nyújtás, körbeérés, 2^31 széles cél, alpha, tint, sávok), keretzónák pixelre több skálán, kép és
  ikonos gomb méretei, üres skin = színek, skinnelt menü két sávban = egyben, a lista képei a dobozban, 3000
  véletlen képkocka. A showcase `ui_skin.bmp`-je ugyanaz a menü egy 64 × 64-es, kódból rajzolt skinnel.

## 7. Elrendezés

A 2. fázisban elkészült forma (`r3dsr_ui.h`):

```c
void r3_ui_virtual(r3_ui *ui, int width, int height);          /* tervezési felbontás; 0, 0: bufferpixel */
void r3_ui_safe_area(const r3_ui *ui, int *x, int *y, int *width, int *height);
void r3_ui_anchor(const r3_ui *ui, r3_ui_anchor_point point, int width, int height, int dx, int dy, int *x, int *y);
void r3_ui_row(r3_ui *ui, int columns, const int *widths);
void r3_ui_grid(r3_ui *ui, int columns, int cell_width, int cell_height);
void r3_ui_column(r3_ui *ui);
```

- **Virtuális felbontás:** az `r3_ui_virtual(ui, 640, 360)` után minden pozíció és méret a terv pixele (UI-pixel).
  A terv a legnagyobb egész szorzóval kerül a képre (`ui.unit`, legalább 1), középre (`ui.origin_x/y`); a maradék
  szegély, amihez a UI nem nyúl. A fontok is a szorzóval nőnek (`scale × unit`, legfeljebb 255). A mérő
  függvények UI-pixelt adnak, az egér bufferpixel marad.
- **Élesség:** minden felezés (középre igazítás, gomb- és cellaszöveg, csúszka- és folyamatjelző-kitöltés)
  egész UI-pixelre kerekít, ezért a 3×-os kép pontosan az 1×-es, minden pixel 3×3-ban. Kivétel a félig átlátszó
  felület (panelháttér, csúszka kitöltése): ennek ditherezése bufferpixelenként megy, így finomabb.
- **Biztonsági sáv és horgonyok:** a sáv a teljes buffer (nem a virtuális kép) mínusz `ui.safe_percent` (alapból
  5%) minden oldalon, UI-pixelben, így széles képen is a sarkokba kerül a HUD. Kilenc horgonypont
  (`R3_UI_TOP_LEFT` … `R3_UI_BOTTOM_RIGHT`) és egy eltolás.
- **Sor és rács:** a sor a következő n widgetet teszi egymás mellé (szélesség pixelben, vagy negatív = a maradék
  része, `NULL` = egyenlő), utána visszaáll egy widget/sorra. A rács az `r3_ui_column`-ig vagy a panel végéig
  tart; a cellaméret 0 = egyenlő szélesség, ill. widgetsor-magasság. Legfeljebb `R3_UI_MAX_COLUMNS` (16) cella
  egy sorban.
- **Cellában** a widget olyan magas, mint a cella: a szöveg függőlegesen középen, a sáv és a vonal megtartja a
  vastagságát, a címkét a `style.label_align` igazítja. A térköz a `style.spacing`.
- **Automatikus méret:** a panel magassága az előző frame-ből jön, az ID szerinti állapottáblából (8.3).
- **Túlcsordulás ellen** a panelek, cellák és a kurzor ±2^28 bufferpixelen belül maradnak.

**Elfogadási teszt** (`tests/test_layout.c`): ugyanaz a 640x360-ra tervezett menü 640x360-on és 1920x1080-on
rajzolva: a parancsok pontosan 3× akkorák, a pixelek a csúszka kitöltését kivéve 3×3-as ismétlések. 2000x1100-on
a menü 40, 10-nél kezdődik, a szegély érintetlen.

## 8. Navigáció és bemenet (a játékok szíve)

### 8.1 Bemenet: műveletek, nem billentyűk

A 3. fázisban elkészült forma (`r3dsr_ui.h`). A régi `mouse_x`, `up`, `activate`, `back` mezők megszűntek; ez
törő változás, a felhasználókban át kell vezetni.

```c
typedef struct {
    int pointer_x, pointer_y; /* bufferpixel; a bufferen kívül (pl. -1) = nincs mutató */
    int pointer_down;
    int scroll;               /* görgő, kattintásokban; pozitív: lefelé */
    uint32_t pressed, held;   /* R3_UI_NAV_UP, _DOWN, _LEFT, _RIGHT, _CONFIRM, _CANCEL, _TAB_PREV, _TAB_NEXT bitjei */
    float dt;                 /* másodperc, az ismétléshez */
} r3_ui_input;
```

- A tervezett `pointer_present` nem kellett: a bufferen kívüli mutató ugyanazt jelenti.

- A játék köti össze a műveleteket a billentyűkkel és a gombokkal, így az átkötés is az ő dolga.
- **Ismétlés:** a lenyomva tartott irány 0,4 s után 0,08 s-onként ismétel. Ezt a UI számolja `held` és `dt`
  alapján, és mindkét érték állítható (`ui.repeat_delay`, `ui.repeat_interval`). Egy frame legfeljebb egyszer
  ismétel, így a hosszú vagy hibás `dt` (NaN, végtelen) nem ugrik át a listán. A `CONFIRM` és a többi nem irány
  nem ismétel.

### 8.2 Fókusz

- **Térbeli navigáció:** a fókusz abba az irányba lép, amerre a legközelebbi widget van, az előző frame-ben
  mért téglalapok alapján. Elsődlegesen az irányba eső távolság, másodlagosan az oldalirányú eltérés számít.
  Sima listában ez ugyanaz, mint most a fel/le, rácsban viszont 2D-ben működik.
- **Fókusz-hatókör:** egy képernyő vagy egy modális ablak a saját widgetjei között tartja a fókuszt.
- **Alapértelmezett fókusz:** képernyőváltáskor egy megjelölt widget (`r3_ui_default_focus`), vagy az első.
- **Visszatéréskor** a képernyő arra a widgetre teszi a fókuszt, amelyiken elhagyták („Beállítások → Vissza”
  után a Beállítások gombon áll).
- **Mutató és gamepad váltása:** ha az egér mozdul, eltűnik a fókuszkeret, és a mutató alatti widget lesz
  kiemelve; ha irányt nyomnak, a keret visszajön. Ez a mostani `navigating` továbbvitele.

*A 3. fázisban elkészült így:*

- A fókusz a widget ID-je (0 = nincs). A frame-ben regisztrált fókuszálható widgetek (legfeljebb
  `R3_UI_MAX_FOCUSABLE`, 128) téglalapja és hatóköre két listában van: az idei és a tavalyi frame-é.
- A lépés pontszáma: a távolság az irányban + 2 × az oldalirányú eltérés; döntetlennél a középpontok távolsága.
  Ha arra nincs semmi, a túloldalról keres újra (körbeér).
- A vízszintes widgetek (jelölőnégyzet, csúszka, választó) elnyelik a balra/jobbra irányt.
- Az első nyomás fókusz nélkül csak megmutatja a fókuszt a belépési ponton (alapértelmezett vagy első widget). Ha
  az egér mozdult és a fókusz rejtve maradt, az első nyomás (irány vagy `CONFIRM`) szintén csak megmutatja, ott,
  ahol volt. Kattintás után viszont a fókusz a kattintott widgeten van, és a `CONFIRM` rögtön megnyomja.
- A frame végén, ha a fókuszált widget eltűnt, a fókusz a belépési pontra kerül (navigálás közben) vagy 0 lesz.
- **Képernyő-verem:** `r3_ui_screen_push/pop`, `R3_UI_SCREEN_DEPTH` (8) mély; teli veremnél a teteje cserélődik.
  A `CANCEL` a frame végén visszalép, ha nincs nyitva ablak és a frame-ben nem váltottak képernyőt.
- **Modális ablak:** címkével azonosítva (`r3_ui_modal_open`, `r3_ui_modal_begin/end`, `r3_ui_modal_close`).
  Elsötétíti a képet (`style.dim`, `style.dim_alpha`), középre kerül, a mögötte lévő widgetek süketek. A `CANCEL`
  csak azt az ablakot zárja be, amelyik a frame elején is nyitva volt; bezáráskor a fókusz visszakerül oda,
  ahonnan megnyitották.

### 8.3 Azonosítók és tárolt állapot

*A 2. fázisban elkészült:* `r3_ui_push_id(ui, int)` / `r3_ui_pop_id`, `r3_ui_next_id(ui, key)` (a fordításhoz:
a következő widget ID-je a kulcs, nem a címke), és az állapottábla (`r3_ui_slot`, `r3_ui_slots`): nyílt címzés
`id % count`-tól; a sosem használt hely zárja a keresést, az előző frame-ben nem használt hely új ID-é lehet. A
beépített tábla 16 hely; most a panelmagasság használja. Az eredeti terv:

- **ID-verem:** `r3_ui_push_id(ui, i)` / `r3_ui_pop_id(ui)` listákhoz, így 50 „Eldob” gomb is megkülönböztethető.
- **Fordítás és ID szétválasztása:** egy lefordított címke változik, az ID-nek nem szabad. A `##` megmarad, és
  jön mellé egy `r3_ui_id("start")` forma, amivel a címke szabadon cserélhető.
- **Állapottábla:** a hívó ad egy `r3_ui_slot slots[N]` tömböt (ID → néhány float: animáció, görgetés). Ami egy
  frame-ben nem szerepelt, annak a helye felszabadul. Ha a tábla betelik, az animáció kimarad, de nem hibázik,
  és `stats.dropped_slots` nő.

## 9. Widgetek játékokhoz

| Widget | Mire | Fázis |
|---|---|---|
| Gomb ikonnal | Menüpontok (`r3_ui_button_icon`) | 4 ✔ |
| Kapcsoló | Be/ki beállítások (a mostani jelölőnégyzet) | 3 ✔ |
| Csúszka egész lépéssel | Hangerő 0–10, nehézség (`r3_ui_slider_int`) | 3 ✔ |
| Választó (`◀ érték ▶`) | Felbontás, nyelv, nehézség: balra/jobbra lapoz egy listán, a végén megáll; `CONFIRM` vagy kattintás a címkén: a következő, körbe. A konzolos menük alapeleme (`r3_ui_choice`) | 3 ✔ |
| Görgethető lista | Mentések, pályák; görgő, a fókusz követése görgetéssel, sáv (`r3_ui_list_begin/end`) | 3 ✔ |
| Fülek | Beállítások (Kép / Hang / Irányítás), `TAB_PREV` / `TAB_NEXT` (vállgombok), körbe (`r3_ui_tabs`) | 3 ✔ |
| Modális ablak | „Biztosan kilépsz?”; elkapja a fókuszt és a `CANCEL`-t | 3 ✔ |
| Képernyő-verem | `r3_ui_screen_push/pop`; a `CANCEL` alapból visszalép | 3 ✔ |
| Leírássor | A fókuszált elem rövid leírása a menü alján (`r3_ui_describe`, `r3_ui_description`) | 3 ✔ |
| Billentyű-átkötés | Egy gomb, ami a következő lenyomást várja; a játék adja a nevet (`r3_ui_binding`) | 5 ✔ |
| Sáv (HUD) | Életerő, kitartás; opcionálisan egy késleltetett „sérülés” szakasszal (`r3_ui_bar`) | 5 ✔ |
| Ikon számlálóval | Lőszer, pénz, tárgyak (`r3_ui_counter`) | 5 ✔ |
| Értesítések | Rövid üzenetek sorban, kiúszással (`r3_ui_notify`, `r3_ui_notices`) | 5 ✔ |
| Gombsúgó | „A: Kiválaszt  B: Vissza” a képernyő alján, a játék ikonjaival (`r3_ui_hints`) | 5 ✔ |

## 10. Animáció és események

- **Animáció:** a kiemelés áttűnése, a megnyomás „rugója”, a képernyőváltás csúszása, az értesítések ki- és
  beúszása. Mind `dt` alapú, az állapottáblában (8.3), és kikapcsolható (`style.animations = 0`), hogy a tesztek
  és a lassú gépek egyszerűek maradjanak.
- **Eseménylista:** a frame végén a UI felsorolja, mi történt: fókusz lépett, megnyomtak valamit, érték változott,
  visszaléptek, hiba történt (pl. nem lehet tovább görgetni). A játék ebből szólaltat meg hangokat. Ez a
  természetes kapcsolat az A3DSR-rel: menühang a mixerből, nem a UI-ból. A UI maga nem ad ki hangot.

*Az 5. fázisban elkészült így:*

- **Eseménylista:** `ui.events` (`{ type, id }`, legfeljebb `R3_UI_MAX_EVENTS` = 16 egy frame-ben, a többi a
  `dropped_events`-ben számolva), az `r3_ui_begin` üríti, az `r3_ui_end` után teljes. Fajtái: `FOCUS` (a
  billentyűk vagy a pad másik widgetre vitték a fókuszt), `HOVER` (az egér másik widgetre ért), `PRESS` (gomb;
  billentyű-átkötés várni kezd), `CHANGE` (jelölőnégyzet, csúszka, választó, fül, átkötés), `BACK` (`CANCEL`
  bezárt egy ablakot, visszalépett egy képernyőt vagy leállította a várakozást) és `BLOCKED` (egy művelet, ami
  semmit sem tett: csúszka vagy választó a végén, irány, amerre nincs widget, `CANCEL` az első képernyőn). Az
  `r3_ui_event_count(ui, type)` megszámolja az egyfajtájúakat; a hangok ritkítása (pl. húzott csúszka) a játéké.
- **Animációk:** `style.animations`, alapból 0: így minden frame az, amit a bemenet csinált, és a beépített
  kinézet bájtra a régi. 1-nél a kiemelés (egér vagy fókusz) 0,1 s alatt tűnik át a widget és a kiemelt színe
  között, és ugyanígy vissza; a megnyomott widget 0,2 s alatt elhalványuló villanást kap (a „rugó” helyett, ami
  egy 565-ös pixelfontnál alig látszana); képernyőváltáskor a panelek 0,2 s alatt csúsznak be az irány szerint
  (modális ablak nem); az értesítések a szélük felé csúsznak ki. Mind `input.dt` alapú. Az állapot a `r3_ui`-ban
  van (egy kiemelt és egy halványuló widget), nem az állapottáblában, mert egyszerre csak egy-egy van belőlük.
- **Sáv:** `r3_ui_bar(ui, key, x, y, w, h, fraction, color)` a `style.widget` (vagy a skin widget-kerete) alapon;
  kulccsal az elvesztett rész `style.trail` színnel `ui.trail_delay` (0,5 s) ideig marad, aztán `trail_speed`
  (a sáv 0,6-a másodpercenként) sebességgel fogy; ami nő, rögtön látszik, és egy újabb veszteség újraindítja a
  várakozást. A nyom az állapottáblában van, a kulcs ID-je alatt.
- **Számláló:** `r3_ui_counter(ui, icon, x, y, align, format, ...)`: ikon, köz, árnyékos szöveg; az igazítás a
  bal szél, a közép vagy a jobb szél; a szélességét adja vissza.
- **Értesítések:** `r3_ui_notify` sorba tesz egyet (legfeljebb 4, egy ötödik kitolja a legrégebbit, 96 bájt),
  `r3_ui_notices(ui, point, dx, dy, width)` a biztonsági sáv egy pontjától a széltől befelé rakja őket
  dobozokba, `ui.notice_time` (3 s) ideig.
- **Gombsúgó:** `r3_ui_hint { icon, key, text }`: ikon vagy egy kis dobozba írt billentyűnév, utána a szöveg;
  `r3_ui_hints(ui, hints, n, point, dx, dy)` egy sorban, a biztonsági sáv egy pontján.
- **Billentyű-átkötés:** `r3_ui_binding(ui, label, key_name)`: címke balra, a billentyű neve jobbra. `CONFIRM`
  vagy kattintás várakoztatja (a név helyén „…”, a UI ezalatt nem vesz műveletet, és az egér sem kattint); a
  következő frame-től 1-et ad, amíg vár, és a játék az első billentyűt vagy gombot, amit lát, beállítja, majd
  `r3_ui_binding_done`. Az indító billentyű nem kötődik be. `CANCEL` vagy kattintás leállítja (`BACK`), és ha a
  widget egy frame-ben nem hívódik meg, a várakozás magától megszűnik.
- **Teszt:** `tests/test_hud.c` (74 ellenőrzés): az események minden művelethez, az animációk nélkül hat frame
  bájtra azonos bármilyen `dt`-vel, az áttűnés, a villanás és a csúszás lépésenként, a sáv és a nyoma frame-ről
  frame-re (fogyás, növekedés, újraindulás), számláló, értesítések minden ponton, súgó, átkötés, felvett és
  közvetlen rajzolás két sávban (sima és skinnelt, animációval), 3000 véletlen frame. A képernyőkép a
  `ui_hud.bmp`. Az A3DSR showcase-ében a panelek hangja az eseménylistából jön (két saját forrás, a hallgatóhoz
  kötve, csillapítás és zengés nélkül), fent HUD számolja a testeket és a hangokat, alatta értesítések, lent
  gombsúgók.

## 11. Tesztelés

- **Parancslista-tesztek:** adott bemenetsorozatra pontosan ezeket a parancsokat várjuk. Gyorsak, és rajzolás
  nélkül futnak.
- **Navigációs tesztek:** rács, lista, modális ablak és képernyő-verem végiglépkedése irányokkal; a fókusz
  sosem kerülhet láthatatlan vagy letiltott widgetre.
- **Font-tesztek:** UTF-8 dekódolás (hibás bájtok is), minden beépített karakter megvan, a mért szélesség
  egyezik a kirajzolttal.
- **Pixeltesztek az R3DSR backenddel:** a mostani `test_ui.c` mintájára, és a 0. fázis bájtpontos egyezése.
- **Robusztussági teszt:** véletlen bemenet sok ezer frame-en át, kis parancslistával és táblával. Nem írhat túl,
  és nem akadhat el; a `test_robustness.c` mintájára.

## 12. Nyitott kérdések (döntés kell a munka előtt)

1. **Név és előtag.** Amíg az R3DSR-ben van, `r3_ui_`. Ha önálló termék lesz, saját név és előtag kell; ezt jobb
   a 6. fázis előtt eldönteni, mert később minden felhasználót érint.
2. **Színformátum.** Csak RGB565, vagy legyen RGBA8888 backend is? Ha a UI más rendererrel is menjen (GPU,
   asztali alkalmazás), a 32 bites szín hasznos, és a parancsban elfér.
3. **Célgépek.** A legkisebb gép (pl. 32 bites ARM 320x240-en) határozza meg a parancslista és a fontok
   méretkeretét.
4. **Érintés.** *Eldöntve a 3. fázisban:* most nem. Egér, görgő és billentyű/gamepad van; a görgetés húzással és
   a nagyobb érintési felület akkor jön, ha egy játék kéri.
5. **Beépített fontok.** *Eldöntve az 1. fázisban:* két saját rajzolású pixelfont (kicsi és nagy). Simított font
   akkor kell, ha egy játék kéri; addig a `make_font.py --ttf` ad bármilyen fontot.

## 13. Fázisok

Minden fázis végén: a négy felhasználó átvive, a tesztek zöldek, és az R3DSR kézikönyv UI-fejezete frissítve.

| Fázis | Tartalom | Kész, ha |
|---|---|---|
| **0. Parancslista** ✔ | A mag parancslistát ír, az R3DSR backend rajzol; a régi API változatlan | A demók és a tesztek képe bájtra egyezik a mostanival |
| **1. Szöveg** ✔ | UTF-8, fontformátum, változó szélesség, ékezetes beépített fontok, igazítás, tördelés, körvonal | „Beállítások”, „Kilépés”, „Hangerő: 80%” helyesen jelenik meg két méretben |
| **2. Elrendezés** ✔ | Virtuális felbontás, horgonyok, biztonsági sáv, sor, rács, ID-verem, állapottábla | Egy 640x360-ra tervezett menü 1920x1080-on 3×-os, élesen |
| **3. Menük gamepaddal** ✔ | Új bemenet, ismétlés, térbeli fókusz, képernyő-verem, modális ablak, fülek, választó, lista görgetéssel, leírássor | Egy teljes menü (Fő → Beállítások → fülek → vissza, kilépés megerősítéssel) végigjárható csak gamepaddal |
| **4. Képek és skinek** ✔ | `r3_draw_image` az R3DSR-ben, kép widget, ikonos gomb, 9-szeletes keretek, skin a stílusban | A showcase menüje saját skinnel, a beépített kinézet változatlan |
| **5. HUD és élet** ✔ | Sávok, ikon számlálóval, értesítések, gombsúgó, billentyű-átkötés, animációk, eseménylista | A Win32 showcase-ben HUD és hangos menü (A3DSR) |
| **6. Önállóság** | A mag fordul R3DSR nélkül (egy sima framebuffer-backenddel); döntés a külön repóról | Egy példa, ami R3DSR nélkül rajzol egy menüt |

Utána, alkalmazásokhoz: szövegbevitel (kurzor, kijelölés, vágólap a platformrétegen át), táblázat, fa nézet,
menüsor, DPI. Ezekhez a parancslista, a font és a fókusz már kész lesz.

## 14. Kockázatok

- **A 0. fázis bájtpontossága:** ha a régi rajzolás sorrendje és a parancslista nem pontosan egyezik, a képek
  eltérnek. Ezért ez az első lépés, a legkisebb változással.
- **A térbeli navigáció furcsa elrendezésekben:** átfedő vagy nagyon eltérő méretű widgeteknél. Erre kell egy
  kézi felülbírálás (`r3_ui_nav_next(ui, irány, id)`).
- **API-változások a négy felhasználóban:** minden törő változás a demókban is átvezetendő, különben szétcsúsznak
  a repók.
- **Teljesítmény:** a parancslista egy plusz lépés. A mostani UI költségét még nem mértem; a 0. fázis előtt és
  után is mérni kell a showcase-ben, 200 frame átlagával, mint az élsimításnál.
