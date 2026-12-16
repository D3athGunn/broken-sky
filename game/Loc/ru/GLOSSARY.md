# Russian glossary: rules and key names

`glossary.json` holds every proper name and term (787) with its one Russian form. Read this page first, then
use the JSON. Never invent a second form for a name that is in it.

## Rules

- **Tone.** A natural Russian MMO translation in the warm storybook tone of the world, not word for word.
- **Case.** Every glossary entry is in the nominative singular (or the dictionary form). The game cannot
  decline names, so build sentences that keep the name in the nominative: "Староста Зорянки — Маэра", not
  "у Маэры". Composite names in the glossary (for example "Ворота Высокого Венца") are fixed and may contain
  other cases inside them.
- **Places that mean something are translated** into short Russian place names. Settlement names capitalise
  every word, as Russian does ("Высокий Венец"). Every other place (road, river, field, gate, square, inn)
  capitalises only the first word and any word that is itself a name ("Разломный тракт", "Фонтан Пяти рук",
  "Подножие Небесных ступеней"). Inn, shop and tea-house names are written without quotation marks.
  Where a place adjective exists, use it rather than a genitive: Dawnglade Square = "Зорянская площадь".
- **Given names are transliterated** by sound, as written, not by English spelling:
  - `aa, uu, ii` stay doubled: Haathek = Хаатек, Uumek = Уумек, Thiira = Тиира.
  - `ae` = `аэ`: Maera = Маэра, Saelis = Саэлис, Aelisse = Аэлисса.
  - `th` = `т`, `zh` = `ж`, `sh` = `ш`, `kh` = `х`, `h` = `х`, `x` = `кс`, `tz` = `ц`, `jh` = `дж`:
    Kazrith = Казрит, Zhaari = Жаари, Xeshra = Ксешра, Tzuura = Цуура, Jhaveth = Джавет.
  - `y` as a vowel = `и` (Ilyra = Илира, Ysren = Исрен); `Ye` at the start = `Йе` (Yezda = Йезда).
  - `l` before a consonant or at the end is soft: Elthoren = Эльторен, Orimel = Оримель, Sorvel = Сорвель.
  - A final silent `-e`: dropped in male names; in female names it becomes `-а` (Tirenne = Тиренна,
    Yrvane = Ирвана, Lissane = Лиссана), except `-elle` = `-ель` (Orelle = Орель, Ysarelle = Исарель).
  - Ordinary English names and human surnames keep their usual Russian spelling: Bram Tolliver = Брам
    Толливер, Tobin Weir = Тобин Уир, Rosalind = Розалинда, Violette = Виолетта.
  - A transliteration that would read as an unpleasant Russian word is adjusted: Vosha = Вожа.
- **Bynames and speaking names are translated:** Hegga Roadmender = Хегга Путеправ, Bolka Softhammer =
  Болка Мягкомолот (a female bearer does not decline it). Words like Old, Uncle, Granny, Sir, Foreman are
  translated (Старый, Дядюшка, Бабушка, Сэр, Бригадир). AI players' playful compound names are translated
  into Russian player nicknames, each word capitalised: Quietarrow = Тихострел, Twoleftboots = Два Левых
  Сапога, Sir Loaf = Сэр Каравай.
- **Creatures, items, skills, classes, races, titles, guilds and quests are translated**, with only the first
  word capitalised unless a word is a name ("Бабушкин клык", "Рунный камень Скалоспина"). Races, mounts and
  world words are lower case, as Russian writes them ("тёмный эльф", "белый олень", "рунный камень").
- **Titles:** a title held by one woman takes the feminine form (Tailor = Портниха, Archer Trainer =
  Наставница лучников); a title held by several people, or by a man, is masculine (Road Warden = Дорожный
  страж). "Mender" is both a class and Saavi's title, so it stays "Целитель". Titles around `{name}` are
  written so that they need no gender: "{name}, дитя ветра".
- **ё** is always written.
- **One English word, one Russian word:** Dawn- = заря/Зорянка, Rim = кромка, Tusk = клык, Furrow = борозда,
  Warden = страж, Guard = стражник, Watch (the faction) = Дозор, Kestrel = Соколиный, Wyrmling = змеёныш,
  Strider = шагун, Driftstone = блуждающий камень, Scale = чешуя, Lamp/Lantern = фонарь, Beacon = маяк,
  Banner = знамя, Glider = планер, Mending = целебный, Loaf = каравай, Landing = посадочный/площадка,
  Skysteps = Небесные ступени, Riftway = Разломный тракт, Glade (in item and creature names) = Зорянский.
- Keys, ids and placeholders such as `{name}` are never translated.
- "Oldcraft" (the world in the game's title) is transliterated as a brand: Олдкрафт.

## Key names

### Places

| English | Russian | Why |
|---|---|---|
| Dawnglade | Зорянка | A short village name from "заря" (dawn); declines like any -ка village |
| Highcrown | Высокий Венец | "Crown" as a city's crown of towers; a settlement, so both words capitalised |
| the Riftway | Разломный тракт | The Rift = Разлом; "тракт" is the old word for a long road |
| the Skysteps | Небесные ступени | The stair to the sky, kept literal |
| The Rift | Разлом | |
| Valley Gate | Долинные ворота | |
| Five Hands Fountain | Фонтан Пяти рук | Five Hands = Пять рук, also the guild |
| The Sixth Chair | Шестой стул | The inn; the stew and the guild use it too |
| The Bannerhouse | Знамённый дом | The guild hall; banner = знамя |
| The Long Look | Дальнозор | A one-word name for the viewpoint; title "с Дальнозора" |
| Kestrel Watch / Kestrel Pass | Соколиный дозор / Соколиный перевал | "Пустельга" reads badly; the kestrel is a small falcon |
| The Lantern Wood | Фонарный лес | |
| The Crownwater | Венчанка | A river name built on Венец |
| The Leap | Прыжок | The glider launch |
| The High Mooring | Верхний причал | For skyships |
| Oldcraft | Олдкрафт | The brand in the game's title |

### Races and classes

| English | Russian | Why |
|---|---|---|
| light elf / dark elf | светлый эльф / тёмный эльф | Usual Russian fantasy terms |
| human / orc / draconid | человек / орк / драконид | Plurals: люди, орки, дракониды |
| Knight / Archer / Mage | Рыцарь / Лучник / Маг | |
| Mender | Целитель | The usual healer class word |
| Skirmisher | Ловкач | "Застрельщик" means a shooter in Russian; the class fights with two knives |

### People

| English | Russian | Why |
|---|---|---|
| Maera, Reeve of Dawnglade | Маэра, Староста Зорянки | ae = аэ; reeve = староста |
| Saelis / Ilyra / Vaenor | Саэлис / Илира / Ваэнор | The scheme above |
| Corin / Oswin | Корин / Освин | Usual English spelling |
| Hegga Roadmender | Хегга Путеправ | Byname translated |
| Hobrek Twice-Fed | Хобрек Дважды Сытый | |
| Bolka Softhammer | Болка Мягкомолот | Her forge is "Кузня Мягкомолот" |
| Old Jhaveth, Teller of Tales | Старый Джавет, Сказитель | |
| Kazrith / Yrvane | Казрит / Ирвана | Female -e = -а |
| Vosha Lampbearer | Вожа Светоноска | "Воша" would read as "вошь" (louse) |
| Road Warden | Дорожный страж | Warden = страж everywhere |
| the Watch | Дозор | Sergeant/Scout of the Watch = Сержант/Разведчица Дозора |
| the Rimcutters / Foreman Brugga | Кромкорезы / Бригадир Бругга | Rim = кромка |

### Creatures

| English | Russian | Why |
|---|---|---|
| Furrow Boar / Furrowling | Бороздный кабан / Бороздёныш | Furrow = борозда |
| Grandmother Tusk | Бабушка Клык | Her drop: Бабушкин клык |
| wyrmling / Cliff Wyrmling | змеёныш / Скальный змеёныш | A young wingless wyrm |
| Old Brasscrest | Старый Медногребень | |
| rift strider / Cragback | разломный шагун / Скалоспин | A walking hillside |
| Driftstone | Блуждающий камень | |
| dusk lizard / Shade Lizard | сумеречная ящерица / Теневая ящерица | Dusk = сумеречный, Shade = теневой |

### Skills, items and other terms

| English | Russian | Why |
|---|---|---|
| Dawn Spark | Искра зари | Dawn = заря, as in Зорянка |
| Mending Light | Целебный свет | Mending = целебный (also Малое целебное зелье) |
| Rune Bolt | Рунная стрела | |
| Stonehold | Каменная хватка | |
| Twin Cut / Six Cuts | Двойной разрез / Шесть разрезов | Cut = разрез |
| the broken sky | расколотое небо | The game's title words |
| the break | раскол | The event; kept apart from Разлом (the Rift) |
| sky shard / runestone | небесный осколок / рунный камень | |
| floating rock / skyship / glider | парящая скала / небесный корабль / планер | |
| silver | серебро | The currency |
| the Windborne | Дитя ветра | Needs no gender next to `{name}` |
