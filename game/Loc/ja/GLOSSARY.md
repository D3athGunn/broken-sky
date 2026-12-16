# Japanese glossary: rules and key names

`glossary.json` holds every proper name and term of the game with its one Japanese form: 1,344 keys, of which
281 are the `Name||name` copies of a name. The game reads it before the other files of this folder, and its form
wins. Read this page first, then use the JSON. **Never invent a second form for a name that is in it.** A name
that is missing gets one form here first, then the text that uses it is written.

## 1. Register

- **One natural Japanese game register everywhere.** It is not translated word for word. Keep the meaning, the
  tone and the joke.
- **Labels, buttons, tabs and item kinds** are short noun phrases with no ending: 「装備」「戻る」「設定」「受ける」
  「スキル」「バッグ」.
- **System messages and help** that speak to the player are whole sentences in です/ます:
  「銀貨が足りません。」「バッグがいっぱいです。」「今は使えません。」
- **Quest objectives** are short phrases in the dictionary form, like a to-do list: 「マエラに話しかける」
  「畑荒らしの猪を倒す（{n}/5）」. Quest text that speaks to the player uses です/ます.
- **Item text** (descriptions, effects) is plain and polite: 「縁が欠けているが、まだ鋭い。」 is fine for a flavour line;
  an effect line is a noun phrase: 「ジャンプの高さ+10%」.
- **The player is not called あなた** unless the sentence cannot stand without it. Japanese leaves the subject out.
- **NPCs speak in character**, naturally:
  - Maera, the reeve, warm and polite: 「ようこそ、暁ヶ原へ。村長のマエラです。」
  - Bolka, the gruff smith: 「刃こぼれか。置いてけ、直してやる。」
  - Granny Tibbet, the kind granny who has "a few small chores" (many): 「あらまあ、よく来たねえ。ほんのちょっとだけ
    手伝っておくれ。」
  - Tam Quickley, the swindler: 「さあさあ、1回10銀貨だよ！玉はどのカップの下かな？」
  - Orc speech is short and blunt, light elves a little formal, War Pigs cheerful and unhurried.
- **AI players chat like Japanese online players:** short, casual, friendly: 「こんばんは」「乙です」「ちょっと売ってくる」.
  English shorthand (brb, gtg, LFG, WTB) becomes the Japanese habit, not the letters: 「すぐ戻る」「落ちます」
  「ヒーラー募集」「買います」.
- **Translate the joke, not the words.** Twoleftboots becomes 左ブーツふたつ; Shrug It Off, the orc's racial, becomes
  へっちゃら; Gone Already, the skirmisher's talent, becomes もういない.

## 2. Writing

- **Full-width punctuation:** 。、！？「」『』（）・：. Quoted speech and a name inside a sentence go in 「」, a quote
  inside a quote in 『』. Names of two or more words in katakana are joined by ・ (ウェナ・パイク).
- **No spaces between words.** Never a half-width space inside Japanese text. A chat command keeps its own spaces
  (`/accept guild`, `/w name text`): it is typed as written.
- **Long vowels in katakana take ー** (ハーセク, ルーン, グライダー).
- **Numbers stay Arabic digits** (1回10銀貨, 5頭). `%`, `+` and `-` stay half-width beside digits (+10%).
- **Only JIS X 0208 characters.** The font has only those; any other character shows as an empty box. Avoid in
  particular the full-width tilde `～` (U+FF5E), the numbered circles ①, the Roman numerals Ⅱ and rare kanji.
  The wave dash `〜` (U+301C) is allowed. **No half-width katakana** (U+FF61 to U+FF9F): Shift-JIS encodes them,
  but they are not in JIS X 0208. Check every value with:

  ```python
  def bad_chars(text):
      out = []
      for c in text:
          try:
              c.encode("shift_jis")
          except UnicodeEncodeError:
              out.append(c)
          if 0xFF61 <= ord(c) <= 0xFF9F:
              out.append(c)
      return out
  ```

- **Keep every `{Argument}` exactly**, with the same name and the same braces. Words may move around them:
  `{Name} says: {Words}` becomes `{Name}「{Words}」`.

## 3. Plurals and counters

Japanese has one plural form, `other`. An English `plural(one=…,other=…)` becomes a counter, or the plain noun:

| English | Japanese |
|---|---|
| `{Count} {Count}\|plural(one=boar,other=boars)` | `猪{Count}{Count}\|plural(other=頭)` (shows 猪5頭) or `猪を{Count}頭` |
| `{Count} {Count}\|plural(one=pelt,other=pelts)` | `毛皮{Count}{Count}\|plural(other=枚)` or `毛皮を{Count}枚` |

Every `{Named}` argument of the English stays in the Japanese. The counters:

| Counter | For |
|---|---|
| 頭 | boars, deer, horses, sheep, striders: large beasts |
| 匹 | wolves, lizards, wyrmlings, fish, moths, small beasts |
| 羽 | birds (kestrels) |
| 体 | driftstones, the Demon: things that are not animals |
| 人 | people, Rimcutters |
| 枚 | pelts, hides, scales, notes, letters, coins |
| 本 | tusks, fangs, antlers, tails, bowstrings, bottles, staves, swords |
| 個 | most other items |
| 袋 / 束 / 箱 | sacks / bundles / crates |

## 4. Names of people

- **Names are written in katakana by sound,** as they are written, not by English spelling:
  - Doubled vowels are long: `aa` = アー, `ii` = イー, `uu` = ウー (Haathek ハーセク, Kiiren キーレン, Uumek ウーメク).
  - `ae` = アエ (Maera マエラ, Saelis サエリス, Aelisse アエリス).
  - `th` = サ行 (Kazrith カズリス, Elthoren エルソレン, Thiira シーラ); `sh` = シ, `zh` = ジ (Zhaari ジャーリ),
    `jh` = ジ (Jhaveth ジャヴェス), `tz` = ツ (Tzuura ツーラ), a first `X` = ザ行 (Xeshra ゼシュラ, Xavrek ザヴレク).
  - `v` = ヴ (Vaenor ヴァエノル, Vosha ヴォーシャ). `y` as a vowel = イ (Ilyra イリラ, Ysren イズレン), `Ye` = イェ.
  - A doubled consonant in a short, hard name is ッ (Hegga ヘッガ, Brugga ブルッガ, Dugga ドゥッガ).
    A doubled `rr` is written ル before the next syllable, not ッ (Burrok ブルロック).
  - Elven endings: `-enne` = エンヌ (Tirenne ティレンヌ), `-ane` = アーヌ (Lissane リサーヌ, Yrvane イルヴァーヌ),
    `-elle` = エル (Orelle オレル, Ysarelle イサレル).
  - Ordinary English names and surnames keep their usual Japanese spelling: Bram Tolliver ブラム・トリヴァー,
    Tobin Weir トビン・ウィアー, Rosalind ロザリンド.
  - Two names that would sound the same are kept apart: Hob ホブ and Hobb ホッブ, Ithren イスレン and Ysren イズレン.
- **A byname made of English words that describes the person is translated** and stands in front with の, as
  Japanese bynames do: Hegga Roadmender = 道直しのヘッガ, Bolka Softhammer = やわ槌のボルカ, Hobrek Twice-Fed =
  二度食いのホブレク, Gorza Lightpurse = 文無しのゴルザ. Her forge keeps the byname: やわ槌の鍛冶場.
- **A surname that is an ordinary English family name stays in katakana,** even when it has a meaning: Pike,
  Oakes, Marlow, Crook, Shearer, Milkwell, Driftwell, Quickley (ウェナ・パイク, タム・クイックリー).
- **Old, Granny, Uncle, Sir, Foreman** are translated: 老ジャヴェス, ティベットばあちゃん, ブラックおじさん, パン卿,
  親方ブルッガ.
- **First names alone** (`Hegga`, `Hegga||name`) are the katakana given name. Four first-name keys are not names
  and get a word that fits every bearer: `Old` = ご老人 (Old Jhaveth and Old Wystan Rudge), `Granny` = ばあちゃん,
  `Road` = 街道守 (the Road Warden), `Highcrown||name` = 衛兵 (the gate guard and the watchman).
- **Titles** are plain Japanese job words: 宿の主人, 語り部, 鍛冶屋, 紋章官, 厩舎長, 灯り番. Trainers are 教官
  (騎士教官). A title is the same for a man and a woman.
- **AI players:** an invented name is katakana (Eshaal エシャール, Torvug トルヴグ). A nickname made of English words
  becomes a Japanese player's handle with the same joke: Quietarrow 静矢, Sunbasker 日向ぼっこ, Notalizard
  トカゲじゃない, Sir Loaf パン卿, Boarhugger 猪だっこ, Nolantern 灯りなし. A word that is also an ordinary given name
  stays a name (Lark ラーク, Linnet リネット, Marigold マリーゴールド, Jasper ジャスパー).
- **Animals' names that are plain words** become kana pet names: Moss コケ, Clover クローバー, Bramble イバラ,
  Burr イガ.

## 5. Places

- **A place name with a meaning is translated,** short and natural, in kanji or kanji with kana, about six
  characters at most: Dawnglade 暁ヶ原, Highcrown 高冠, the Great Fall 大滝, the Riftway 裂け谷街道.
- A name without a meaning is katakana. `Oldcraft`, the world in the game's title, is the brand オールドクラフト.
- The three hamlets are 村: Sheafton 麦束村, Hewnwood 木挽村, Fleecefold 羊囲い村.
- An inn, a tea house and other houses with a sign take 亭: 六番目の椅子亭, 青屋根亭. The bare object "the sixth
  chair" is 六番目の椅子.
- "The" and "the" are dropped: The Crag 岩山, the Skysteps 空の石段.

## 6. Races, classes and creatures

| English | Japanese | Why |
|---|---|---|
| light elf / dark elf | ライトエルフ / ダークエルフ | ダークエルフ is the established word; its pair follows it |
| human | 人間 | Plainer and warmer than ヒューマン |
| orc | オーク | Established |
| draconid | 竜人 | The established Japanese word for dragon-folk; 竜 everywhere, never 龍 |
| War Pig | ウォーピッグ | No Japanese word exists; katakana keeps the swagger |
| Knight | 騎士 | The five classes are all native words, so they read as one set |
| Archer | 弓使い | Pairs with 魔法使い; 弓兵 is a soldier, アーチャー breaks the set |
| Mage | 魔法使い | The storybook word; fits a mage who asks the runestones for help |
| Mender | 癒し手 | "One who mends"; also Saavi's title. 回復 is the role word (回復・軽い攻撃) |
| Skirmisher | 双剣使い | The class fights with two blades; a literal word would mean a shooter |

Races and classes are one word for singular and plural (ライトエルフ for "light elf" and "light elves").

- **Creatures** use the established word where one exists: wyrmling 幼竜, the Demon デーモン, a young boar ウリ坊
  (Furrowling 畑荒らしのウリ坊). Otherwise a short kanji name: rift strider 闊歩獣, Driftstone 漂い石, Cragback 岩背.
- **Common animals in kanji** (馬, 鹿, 羊, 狼, 猪, 隼, 蛇); **the others in katakana** (トカゲ, ハチドリ, サソリ, キノコ).
- **Skills** are short game names: 一太刀, 盾突進, 速射, ルーンボルト, 暁の火花, 六連斬. A talent branch is one word
  (鉄壁, 突撃, 遠矢, 俊足, 縛り手, 砕き手, 労り手, 灯し手, 歩法, 乱舞).

## 7. One English word, one Japanese word

| English | Japanese | | English | Japanese |
|---|---|---|---|---|
| Dawn- | 暁 | | Glade (items, creatures) | 暁ヶ原の |
| Rim- (Rimside) | 崖縁 | | Rimcutter | 崖削り |
| Rift | 裂け谷 | | Skysteps, Skystep | 空の石段 |
| Crown (water) | 冠 | | Tall | のっぽ |
| Tusk | 牙 | | Furrow | 畑荒らし |
| Wyrm | 竜 | | Wyrmling | 幼竜 |
| Strider | 闊歩獣 | | Driftstone | 漂い石 |
| Crag | 岩山 (Cragback 岩背) | | Scale | 鱗 |
| Shard | 欠片 | | Rune, runestone | ルーン, ルーン石 |
| Dusk | 宵 | | Shade | 影 |
| Ember | 熾火 | | Ashhorn | 灰角 (Ashwood トネリコ) |
| Brasscrest | 真鍮とさか | | Kestrel | 隼 |
| the Watch | 見張り隊 | | Watchman | 番兵 |
| Warden | 守 (Road Warden 街道守) | | Guard | 衛兵, 門番 at a gate |
| Reeve, Headwoman | 村長 | | Trainer | 教官 |
| Lamp | ランプ | | Lantern | ランタン |
| Lamplighter | 灯り番 | | Lampbearer | 灯り持ち |
| Beacon | かがり火 | | Banner | 旗 (Bannerhouse 旗の館) |
| Mending | 癒し | | Draught, potion | 水薬 |
| Glider | グライダー | | Mount | 騎獣 |
| Milestone | 一里塚 | | Sweetgrass | 甘い草 |

**Items:** Sword 剣, Blade 刃, Sabre サーベル, Bow 弓, Daggers 短剣, Knives ナイフ, Staff 杖, Rod 短杖, Crook 牧杖,
Shield 盾, Kite 凧形盾; Breastplate 胸当て, Plate 板金鎧, Cuirass 胴鎧, Hauberk 鎖かたびら, Mail 鎖鎧, Brigandine
鋲打ち鎧, Jerkin 革胴着, Gauntlets 籠手, Gloves 手袋, Bracers 腕甲, Greaves すね当て, Legguards 脚甲, Leggings 脚当て,
Trousers ズボン, Boots ブーツ, Sabatons 鉄靴, Cloak 外套, Tabard 紋章衣, Ring 指輪, Pendant ペンダント, Girdle 帯,
Belt ベルト, Charm お守り. "X's Y" and "X Y" are XのY: 街道守の外套, 灰角の剣.

**The game's words:** quest クエスト, quest log クエストログ, guild ギルド, party パーティー, whisper ささやき,
silver 銀貨, health 体力, experience 経験値, level レベル, skill スキル, talent タレント, trainer 教官, mount 騎獣,
glider グライダー, hero 英雄, bag バッグ, loot 戦利品, trophy 狩猟品, fast travel ファストトラベル.
Equipment slots: メインハンド, オフハンド, 手, 手首, 紋章衣, 首, 腰, 胴, 脚, 足, 指輪, 背中.

## 8. Key names

| English | Japanese | Why |
|---|---|---|
| Dawnglade | 暁ヶ原 | "Dawn" + an open place in the woods; reads as both the village and its lands |
| Highcrown | 高冠 | The city high on the plateau, crowned with towers |
| the Riftway | 裂け谷街道 | 街道 is the old word for a long road between towns |
| The Rift | 裂け谷 | A native, readable word for the great chasm |
| the Skysteps | 空の石段 | Stone steps up the cliff, like a long stair to a shrine |
| The Great Fall | 大滝 | |
| The Crownwater | 冠川 | The river takes 冠 from Highcrown |
| Sheafton / Hewnwood / Fleecefold | 麦束村 / 木挽村 / 羊囲い村 | Farm, sawyers, sheep; 木挽 is the old word for sawyer |
| The Long Look | 遠見台 | A lookout; its title is 遠見台の{name} |
| Kestrel Watch / Kestrel Pass | 隼の見張り塔 / 隼峠 | 隼 reads well; the kestrel's own name is long |
| Five Hands Fountain | 五つの手の泉 | Five Hands is also the guild 五つの手 |
| The Sixth Chair | 六番目の椅子亭 | The inn; its stew and its regulars use the same name |
| The Bannerhouse | 旗の館 | The guild hall |
| The Leap / The High Mooring | 跳び台 / 天空桟橋 | The glider launch; the skyships' pier |
| Maera, Reeve of Dawnglade | マエラ、暁ヶ原の村長 | |
| Saelis / Ilyra / Vaenor / Corin / Oswin | サエリス / イリラ / ヴァエノル / コリン / オズウィン | The scheme in section 4 |
| Hegga Roadmender, Road Warden | 道直しのヘッガ、街道守 | Byname translated and put first |
| Bolka Softhammer | やわ槌のボルカ | Her forge: やわ槌の鍛冶場 |
| Old Jhaveth, Teller of Tales | 老ジャヴェス、語り部 | 語り部 is the traditional storyteller |
| Granny Tibbet | ティベットばあちゃん | Warm, as the village calls her |
| Tam Quickley, Games of Chance | タム・クイックリー、運だめし | The swindler's sign: "try your luck" |
| the Watch | 見張り隊 | Sergeant 班長, Scout 斥候 |
| the Rimcutters / Foreman Brugga | 崖削り団 / 親方ブルッガ | |
| Grandmother Tusk | 牙のおばば | Her tusk: おばばの牙 |
| Furrow Boar | 畑荒らしの猪 | What it does to the barley |
| wyrmling / Old Brasscrest | 幼竜 / 老いた真鍮とさか | |
| rift strider / Cragback | 闊歩獣 / 岩背 | A walking hillside |
| Driftstone | 漂い石 | |
| the broken sky / the break | 割れた空 / 空割れ | The game's title and the event; kept apart from 裂け谷 |
| sky shard / runestone | 空の欠片 / ルーン石 | |
| floating rock / skyship / glider | 浮き岩 / 空船 / グライダー | |
| silver | 銀貨 | The currency; "{Silver} silver" is {Silver}銀貨 |
| mount | 騎獣 | Covers horses, stags, boars, wyrmlings, lizards and striders |
| the Windborne | 風乗り | Title: 風乗りの{name} |
| Oldcraft | オールドクラフト | The brand |

## 8b. Terms added while translating (9 Dec 2026)

Every chunk of the first translation added these; they are now as binding as the table above.

| English | Japanese | Note |
|---|---|---|
| anvil (the trainer's map mark) | 金床 |  |
| Armour (the stat) | 防御力 | The stat; 防具 stays the item kind |
| bollard | 係船柱 |  |
| bro||Dabney's word for the hero | 兄弟 |  |
| Brugga | ブルッガ |  |
| camera zoom-out distance | カメラの最大引き距離 |  |
| Captain Vaenor | ヴァエノル隊長 | Name first, then the title |
| chance of a critical hit | クリティカル率 |  |
| clutch | 一族 |  |
| cooldown | クールダウン |  |
| copper ore | 銅鉱石 |  |
| critical hit | クリティカル |  |
| damage | ダメージ |  |
| Earlyrisers||the family | 「早起き」の一家 |  |
| elven silver | エルフ銀 |  |
| experience from quests | クエストの経験値 |  |
| fellers | 伐採人 |  |
| first bell | 一番鐘 |  |
| friend | 旅人 | Stands in for {player} while the hero has no name; reads well with さん (旅人さん) |
| friend (ally) | 味方 |  |
| greatest health | 最大体力 |  |
| group | パーティー |  |
| guild book | ギルド台帳 |  |
| hand in (a quest) | 報告 |  |
| healer | ヒーラー |  |
| health back on a kill | 撃破時の体力回復 |  |
| Hen House | 鶏小屋 |  |
| Hit pause | ヒットストップ |  |
| hoard | 財宝 |  |
| hold (the root effect; as in Stonehold 石縛り) | 縛り |  |
| honeycake | 蜂蜜菓子 |  |
| interface | UI |  |
| is ready again after N seconds | N秒後に再使用できる |  |
| Jhaveth | ジャヴェス |  |
| lens grinder | レンズ磨き |  |
| linen | リネン |  |
| Log Road | 木こり道 |  |
| mittens | ミトン |  |
| mounted speed | 騎乗時の速度 |  |
| necklace | 首飾り |  |
| notice (on a notice board) | 貼り紙 |  |
| Old Wystan | 老ウィスタン |  |
| pack | 背負い袋 |  |
| Race ability | 種族能力 |  |
| Reeve Maera | マエラ村長 | Name first, then the title |
| Rimside | 崖縁 |  |
| Rimside signpost | 崖縁の道標 |  |
| river glass | 川ガラス |  |
| ruined watchtower | 崩れた見張り塔 |  |
| seed oats | 燕麦の種 |  |
| Sergeant Corin | コリン班長 | Name first, then the title |
| shoulder stone | 肩石 |  |
| sight (through the spyglass) | 景色 |  |
| signpost | 道標 |  |
| signpost with five arms | 五方向の道しるべ |  |
| sky glass | 空ガラス |  |
| slot | スロット |  |
| slow (the effect; as in Slow Ground 鈍足の地) | 鈍足 |  |
| stile | 踏み越し段 |  |
| stun | スタン |  |
| tank | タンク |  |
| tanner | 皮なめし屋 |  |
| taper | 付け木 |  |
| target | ターゲット |  |
| teal | 碧色 |  |
| the Fall | 大滝 |  |
| the glass||Ilyra's spyglass | 遠眼鏡 |  |
| the old wyrm | 老いた竜 |  |
| The paddock | 囲い場 |  |
| the village | 村 |  |
| the village watch | 村の番兵 |  |
| the watch||Highcrown's city watch in Gate Court (Tam Quickley's quest) | 番兵 |  |
| title (an earned title) | 称号 |  |
| toolsmith | 道具鍛冶 |  |
| valley road | 谷の道 |  |
| wardens||Highcrown's wardens sent for the rim | 守り手 |  |
| way (a talent branch to choose) | 道 |  |
| waystone | 道標 |  |
| wick | 灯芯 |  |
| wood store | 材木置き場 |  |
| wool tally | 羊毛の勘定書 |  |
| World of Oldcraft | ワールド・オブ・オールドクラフト |  |
| Wystan | ウィスタン |  |
| {Skill}, rank 2 | {Skill}（ランク2） |  |

## 9. Open questions

- **The game's title** is translated (割れた空). If the title screen and the store pages are to keep a brand in
  katakana (ブロークン・スカイ), confirm the spelling, and `The Broken Sky` changes here.
- **`Old`, `Road` and `Highcrown||name`** are first-name keys that are not names (section 4). The words chosen fit
  every bearer; a separate first name per person would need new keys in the game.
- **Drawn Shot 強射 and Ringing Blow 響く一撃** are plain; a reviewer who plays archers or knights may prefer other
  names. Change them here only, and in every text that names them.
- **Armour:** 防具 is the item kind and 防御力 the stat (`{Value} Armour` is 防御力{Value}). One word for both
  would read as a number of pieces.
- **Latin letters kept** where Japanese players use them: keyboard labels (Enter, Tab, Esc, Shift and the like),
  chat commands (/w, /dance), and the chat habits おk and 準備OK.
