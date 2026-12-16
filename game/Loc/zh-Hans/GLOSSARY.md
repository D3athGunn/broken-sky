# Chinese (Simplified, zh-Hans) glossary: rules and key names

`glossary.json` beside this page holds every proper name and term of the game with its one Chinese form. Read this
page first, then use the JSON. Never invent a second form for a name that is in it. `Tools/Loc/loc.py` reads the
glossary before every other file of the culture, so a name's entry there is the name everywhere.

## Rules

- **Register.** Mainland Simplified Chinese as a good MMO translation reads: natural, warm, a little storybook, never
  word for word. The game speaks to the player as 你 (never 您), the same everywhere. People of the world speak as
  people do: a granny scolds kindly, a swindler wheedles, a guard is curt. Keep the humour (the swindler, the
  granny's chores, the AI players' banter); a joke may change its words to stay a joke in Chinese.
- **Punctuation.** Full-width: ，。！？：；、（）“”‘’……——, and the dash `——` is two U+2014. Quotes are “ ” and ‘ ’. No spaces between Chinese
  characters, and none between Chinese and a number or an argument (`{Count}头野猪`, `{Name}说：`). Latin letters,
  digits and keys stay as they are (`F`, `Shift`, `Esc`, `/wish`).
- **Arguments are kept exactly:** `{Name}`, `{player}`, `{Count}`; a plural block keeps its argument and has only the
  form `other`: `{Seconds}{Seconds}|plural(other=秒)`. A line break `\n` stays where it is. Keys, ids, console
  commands and slash commands are never translated.
- **People's given names are transliterated** by sound, as written, with the usual Xinhua characters; the parts of a
  name are joined with the name dot `·` (U+00B7, never U+30FB) (Bram Tolliver = 布拉姆·托利弗). Women's names may use the characters
  customary for them (娜, 莉, 丝, 雅, 薇). Say the name aloud from its spelling: `ae` as in "Maera", `th` as t, a
  doubled vowel as one long vowel.
- **Bynames and speaking names are translated** and joined with `·`: Hegga Roadmender = 赫加·修路人. Titles and
  words like Old, Uncle, Granny, Sir, Foreman are translated and put where Chinese puts them (老, 大叔, 奶奶, 爵士,
  工头): Granny Tibbet = 蒂贝特奶奶, Uncle Brakk = 布拉克大叔, Sir Loaf = 面包爵士.
- **AI players' playful names** are translated into short Chinese player nicknames (two to five characters) that keep
  the joke: Quietarrow = 静箭, Twoleftboots = 两只左靴.
- **Places that mean something are translated**, short (two to four characters where possible): a town 城, a village
  or hamlet 村, a wood 林, a camp 营地, a gate 门, a bridge 桥, a square 广场. One word of a place name is translated
  the same way in every name that has it (Kestrel = 红隼 in Kestrel Pass and Kestrel Watch).
- **Creatures, items, skills, classes, races, titles, guilds, quests** are translated as names a Chinese player
  expects: short, vivid, no articles. Races, classes and mounts have no plural form: the same word stands for one and
  many. A skill's rank is written `劈砍（2级）` for "Hew, rank 2".
- **Lower-case words of the world** (`runestone`, `glider`) are ordinary nouns in Chinese and are used the same way in
  running text.

## Key names (fixed; everything else follows them)

| English | Chinese |
|---|---|
| The Broken Sky, the broken sky | 破碎天空 |
| the break (the day the sky broke) | 天裂 |
| Light Elf, light elves | 光精灵 |
| Dark Elf, dark elves | 暗精灵 |
| Human, humans | 人类 |
| Orc, orcs | 兽人 |
| Draconid, draconids | 龙裔 |
| War Pig, War Pigs | 战猪 |
| Knight | 骑士 |
| Archer | 弓箭手 |
| Mage | 法师 |
| Mender | 治愈师 |
| Skirmisher | 游斗士 |
| Dawnglade | 晨曦村 |
| Dawnglade Square | 晨曦村广场 |
| Highcrown | 高冠城 |
| the Great Fall | 大瀑布 |
| the Riftway | 裂谷大道 |
| the Skysteps | 天阶 |
| the Long Look | 远眺台 |
| Kestrel Watch | 红隼哨塔 |
| Gate Court | 城门广场 |
| the Lantern Wood | 灯笼林 |
| the Crownwater | 冠水河 |
| the Watch | 守卫队 |
| the Rimcutters | 凿崖帮 |
| runestone | 符文石 |
| floating rock | 浮石 |
| skyship | 飞空艇 |
| glider | 滑翔翼 |
| sky shard | 天空碎片 |

## Recurring word choices (from the glossary's making)

These are the word choices behind `glossary.json`. Use them the same way in lines, quests, items and the interface.

### The name separator

- The parts of a name are joined with `·` (U+00B7, the Chinese name dot), never the katakana middle dot (U+30FB). The game's
  Chinese face has U+00B7 (lane fx's subset keeps U+00A0-00FF and U+2000-206F besides GB2312), and
  `check_zh.py` refuses U+30FB. Example: 赫加·修路人.
- The dash `——` (two U+2014) and the curly quotes are in the face too and may be used.

### Places

| English | Chinese | Examples |
|---|---|---|
| Wood (a forest) | 林 | The Low Wood 矮林, Sawpit Wood 锯坑林, Burrwood 苍耳林, Briarley's Wood 布赖尔利林 |
| wood (timber) | 木 | Hewnwood 伐木村, Ashwood Bow 白蜡木弓, the Log Road 运木道, Wood Store 柴房 |
| Copse | 树丛 | Oatfield Copse 燕麦田树丛, Lambswool Copse 羊羔毛树丛, Copse Mushroom 树丛蘑菇 |
| Camp | 营地 | Rimside Camp 崖畔营地, Lamplighters' Camp 点灯人营地 (camp fire 营火) |
| Field | 田 | The Barley Field 大麦田, The West Field 西田, The South Field 南田, The Stream Field 溪田 |
| Meadow | 草甸 | Sweetgrass Meadow 甜草甸, The Long Meadow 长草甸, Meadow Horse 草甸马 |
| Green (a village green) | 草坪 | Landing Green 着陆草坪, Fledgling Green 雏鸟草坪 |
| Gate | 门 | Valley Gate 山谷门, Riftway Gate 裂谷大道门, West Gate 西门, paddock gate 围场门 |
| Gate (in Highcrown) | 城门 | Gate Court 城门广场, Gate Street 城门街, Highcrown's gate 高冠城门 |
| Bridge | 桥 | Stream Bridge 溪桥, The Falls Bridge 瀑布桥, The Rope Bridge 绳桥 |
| Square | 广场 | Dawnglade Square 晨曦村广场 |
| Pass | 山口 | Kestrel Pass 红隼山口, The Pass Rocks 山口乱石 |
| hamlet | 村 | Sheafton 麦束村, Hewnwood 伐木村, Fleecefold 羊圈村 |
| Stream | 溪 | Stream Bridge 溪桥, The Mill Stream 磨坊溪, stream fish 溪鱼 |
| Rock | 石 | The Grounded Rock 搁浅石, the Fallen Rock 坠石, The Split Rock 裂石 |
| Crag | 岩 | The Crag 峭岩, Cragback 岩背, Cragheart Shard 岩心碎片, Crag Collar 岩石颈圈 |
| Croft | 农舍 | Tibbet's Croft 蒂贝特农舍, Croft Potato 农舍土豆 (Crofter, her title, is 小农) |
| Glade (not in Dawnglade) | 林间 | Glade Sheep 林间绵羊, Glade Cider 林间苹果酒 |
| Steps (the Skysteps) | 天阶 | Lanterns of the Steps 天阶灯笼会, Lizards Below the Steps 天阶下的蜥蜴, Skystep Honeycake 天阶蜂蜜糕 |

Some place names gain the word for what the place is: The Blue Roof 蓝顶茶馆 (but Blue Roof Tea 蓝顶茶), The Open Wing
展翼工坊, The Tall Sails 高帆风车, The Old Wheel 老水车 (a water mill). Others: The Yard 校场, The Leap 飞跃台,
The Practice Step 练习台, The Trailhead 山径口, The High Mooring 高空泊台, The Spire 尖塔, The Wallwalk 城墙道,
The Watch's Post 守卫队哨所, Stag Rise 鹿岗, Strider Ground 行者之地, The Hunter's Hide 猎人窝棚, The Bannerhouse
旗帜厅, Market Row 集市街, Reeve's House 村长之家, The Sixth Chair 第六椅 (the chair itself, lower case: 第六把椅子).

### Recurring name parts

| Part | Chinese | | Part | Chinese |
|---|---|---|---|---|
| Kestrel | 红隼 | | Rift | 裂谷 (Riftway 裂谷大道, rift strider 裂谷行者, Riftglass 裂谷琉璃) |
| Rim | 崖 (Rimside 崖畔, Thin the Rim 崖边清剿) | | Rimcutter(s) | 凿崖帮 (Rimcutter's Mail 凿崖帮锁甲) |
| Sky | 天 / 天空 (Sky Shard 天空碎片, Shattered Sky 碎天) | | Crown | 冠 (Highcrown 高冠城, Crownwater 冠水河: kept whole in items, 冠水河斗篷) |
| Lantern | 灯笼 | | Lamp / Lamplighter | 灯 / 点灯人 |
| Lampbearer | 提灯者 | | Beacon | 烽火 |
| Tusk | 獠牙 | | Grandmother (the old sow) | 婆婆: Grandmother Tusk 獠牙婆婆, Tuskmother 獠牙母 |
| Shard | 碎片 | | Glass (Riftglass, Spireglass, Shardglass) | 琉璃 |
| Rune | 符文 | | Wyrm / wyrmling | 龙 / 幼龙 |
| Strider | 行者 | | Driftstone / Drift | 飘石 |
| Brasscrest / Brass Crest | 铜冠 | | Cragback | 岩背 |
| Ash (cinder: Ashhorn, Ashlily, Ashgrin) | 烬 | | Ember | 焰 (Emberwing 焰翼, Ember Spit 喷焰) |
| Dusk | 暮 | | Night (Nightvane) | 夜 (Nightvane 夜翎) |
| Dawn (not Dawnglade) | 晨 (Dawn Spark 晨光火花, Dawnsun 晨阳) | | Frostbloom | 霜花 |
| Stag | 鹿 (white stag 白鹿, Dapple Stag 花斑鹿) | | Hind | 雌鹿 |
| Boar | 野猪 (war boar 战斗野猪, since 战猪 is the race) | | Furrow | 犁沟 |
| Lizard | 蜥蜴 | | Shade | 影 |
| Moss | 苔 (Moss the hind 小苔) | | Bramble | 荆棘 |
| Burr | 苍耳 (Burr the dog, Burrwood 苍耳林) | | Clover (the cart horse) | 三叶草 |
| Glider (also the tip label) | 滑翔翼 | | Landing | 着陆 (Soft Landings 软着陆) |
| Reeve | 村长 | | Road Warden / Roadwarden | 巡路官 |
| the Watch | 守卫队 | | Watchman | 守卫 (watchtower 哨塔) |
| Lookout | 哨兵 | | Hunter | 猎人 (also the AI types: 沿路猎人, 精英猎人) |
| Drover / Drove | 赶羊人 / 赶羊 | | Feller | 伐木工 |
| Dreamer | 梦客 | | Earlyriser | 早起人 |
| silver | 银币 | | Draught | 药剂 |

### Titles and the first name alone

- Old 老 before the name (老贾维特); Granny 奶奶, Uncle 大叔 and Foreman 工头 after it (蒂贝特奶奶, 布拉克大叔, 布鲁加工头);
  Sir 爵士 after it (面包爵士). The first-name entries follow: Old = 老, Granny = 奶奶.
- "Road" (the first word of the patrol called Road Warden) is 巡路官, the whole title, so its short name still reads.
- Earned titles go in front of the name: 远眺台的{name}, 守卫队之友{name}, 点灯人{name}, 乘风者{name}, 晨曦村的{name}.
  The title alone is the same words without `{name}` (远眺台的, 晨曦村的).

### People

- Given names, and the surnames of humans, are transliterated (布拉姆·托利弗, 赫斯塔·马洛). The bynames of orcs are
  translated: 修路人, 吃双份 (Twice-Fed), 软锤, 翻篱笆, 扛山, 分面包人, 迟行者, 提灯者, 坐石人, 早起人, 双锯, 奶泉,
  远行人, 轻钱袋.
- Recurring sounds: th = t (Haathek 哈泰克, Kazrith 卡兹里特, Thiira 蒂拉); ae = ai/ei (Maera 梅拉, Saelis 赛莉丝,
  Thaevi 泰薇); doubled vowels are one vowel (Uumek 乌梅克, Kuuri 库莉); X- = 泽 (Xeshra 泽什拉, Xavrek 泽夫雷克);
  zh- = 扎/哲/朱 (Zhaari 扎莉, Zheris 哲里斯, Zhuren 朱伦); -elle/-enne = 蕾尔/蕾恩; women's names take 莉, 丝, 娜,
  薇, 蕾, 芙 (Ilyra 伊莉拉, Vosha 沃莎).
- AI players' playful names are short nicknames: Quietarrow 静箭, Twoleftboots 两只左靴, Notalizard 我不是蜥蜴,
  Sunbasker 晒太阳, Threeboars 三头野猪, Nolantern 无灯笼, Sir Loaf 面包爵士. Ordinary given names among them are
  transliterated (Rosalind 罗莎琳德, Linnet 琳妮特); flower and bird names are translated (Marigold 金盏花, Lark 云雀).

### Items

- Pattern: owner or set name, then the piece, with no 的 (巡路官斗篷, 红隼护手); a person's own thing keeps 的
  (奥斯温的哨子, 伊莉拉的备用镜片). Quantities read as a measure word (一袋木炭, 一桶猪食, 一轮羊圈村奶酪).
- Weapons: Sword 剑 / 长剑 (守卫长剑, 苍月剑), Blade 之刃 (日耀之刃), Sabre 弯刀, Bow 弓, Daggers 匕首, Knives 短刀,
  Staff 法杖, Rod 短杖, Crook 曲杖, Shield 盾 / 盾牌, Kite (shield) 鸢盾.
- Armour pieces: chest Breastplate 胸甲, Plate 板甲, Cuirass 胸铠, Hauberk 锁子甲, Mail 锁甲, Brigandine 镶钉甲,
  Jerkin 皮甲, Vest 背心, Tunic 外衣, Shirt 衬衫, Quilted Coat 棉袍; hands Gauntlets 护手, Gloves 手套; legs
  Greaves 胫甲, Legguards 护腿, Leggings 腿甲, Breeches 马裤, Trousers 长裤; feet Sabatons 铁靴, Boots 靴.
- Jewellery: Ring 戒指, Band 指环, Signet 印戒, Pendant 吊坠, Torc 项圈, Collar 颈圈, Locket 挂坠盒, Belt 腰带,
  Girdle 束腰, Sash 绶带, Charm 护符, Cloak 斗篷, Wool Cloak 羊毛斗篷 with the colour in front (茜红, 赭黄, 烟灰,
  胡桃色, 石楠紫, 炭黑).
- Blessings: X祝福 (活力祝福, 激昂祝福, 守护祝福, 洞察祝福). The glossary has no item quality words.

### Skills and roles

- Skill rank: `劈砍（2级）` for "Hew, rank 2": full-width brackets, no space.
- Recurring skill words: Shot 射击, Volley 齐射, Draw 弓 (Drawn Shot 满弓射击, the Long Draw 满弓, Steady Draw 稳弓),
  Cut 斩, Flurry 乱舞, Hold 束缚 (Stonehold 石缚), Rush 猛冲, Sweep 横扫, Stamp 践踏, Charge 冲锋, Swing 挥,
  Ground 之地 (宁静之地), Glow 辉 (守护辉光, 余辉), Keen 锐, Quiet 静, Mending 治愈 (治愈之光, 初级治愈药剂).
- Talent branches are short nouns: the Wall 铁壁, the Charge 冲锋, the Long Draw 满弓, the Quick Foot 快步, the Binder
  束缚者, the Breaker 粉碎者, the Tender 抚慰者, the Kindler 引火者, the Step 步法, the Flurry 乱舞.
- Racial skills may be four-character idioms: Long Stride 大步流星, Broad Back 虎背熊腰, Firm Stance 站稳脚跟,
  Unhurried 从容不迫; Gone Already 溜之大吉 and Light Feet 身轻如燕 keep the joke.
- Class roles use a full-width comma: 近战，坚韧. Trainers are X训练师 (治愈师训练师, 滑翔翼训练师).

### Quest and notice titles

- Short, plain Chinese, with no brackets or quotes and no full stop; a question keeps `？` (瓦里克在哪儿？).
- "X for Y" notices read as "给Y的X" or "Y要X" (给点灯人的蜂蜜, 马厩要甜草); "Word for Y" is 给Y捎信.
- Jokes kept on purpose: An Early Riser 一个早起人 (the Earlyrisers are 早起人), Gone for a Log 取木未归,
  Ten Silver a Go 十银币一局, Five Will Do 五朵就够, Clover Wanders 三叶草又走丢了.
