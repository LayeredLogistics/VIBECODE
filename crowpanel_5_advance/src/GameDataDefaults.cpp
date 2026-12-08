#include "GameDataDefaults.h"

namespace sunkpint {
namespace GameDataDefaults {

namespace {

constexpr const char kDefaultClassesJson[] = R"JSON({
  "version": 1,
  "classes": [
    {
      "id": "keg_knight",
      "name": "Keg-Knight",
      "title": "Brewery Bulwark",
      "perk": "Starts each room with +3 Block while holding ale.",
      "hp": 30, "ap": 6, "gold": 50, "d20_bonus": 1,
      "starter_cards": ["keg_slam", "hold_my_ale", "tap_the_cask", "bar_brawl"]
    },
    {
      "id": "hex_slinger",
      "name": "Hex-Slinger",
      "title": "Cursed Six-Shooter",
      "perk": "First ranged Hex each turn deals +2 bonus damage.",
      "hp": 22, "ap": 6, "gold": 55, "d20_bonus": 2,
      "starter_cards": ["cursed_slug", "hex_ricochet", "jinx_mark", "smoke_bomb"]
    },
    {
      "id": "back_alley_bastard",
      "name": "Back-Alley Bastard",
      "title": "Gutter Opportunist",
      "perk": "+2 DMG when striking flanked or blinded targets.",
      "hp": 24, "ap": 6, "gold": 65, "d20_bonus": 3,
      "starter_cards": ["pocket_sand", "cheap_shot", "filch_coin", "alley_step"]
    },
    {
      "id": "plague_barber",
      "name": "Plague-Barber",
      "title": "Unsanitary Sawbones",
      "perk": "Tonic cards also cleanse 1 Poison or Bleed stack.",
      "hp": 25, "ap": 6, "gold": 50, "d20_bonus": 1,
      "starter_cards": ["leech_jar", "rusty_lancet", "bone_tonic", "miasma_mist"]
    },
    {
      "id": "tax_collector",
      "name": "Tax-Collector",
      "title": "Guild Repo Agent",
      "perk": "Gain +2 Gold whenever you deal direct card damage.",
      "hp": 24, "ap": 6, "gold": 80, "d20_bonus": 2,
      "starter_cards": ["audit_strike", "seize_assets", "late_fee", "bribe_guard"]
    },
    {
      "id": "barrel_mancer",
      "name": "Barrel-Mancer",
      "title": "Coopercraft Pyromage",
      "perk": "Explosive casks deal +2 splash damage to neighbors.",
      "hp": 21, "ap": 6, "gold": 50, "d20_bonus": 1,
      "starter_cards": ["booze_bomb", "oak_barricade", "yeast_eruption", "hoop_snare"]
    },
    {
      "id": "doom_bard",
      "name": "Doom-Bard",
      "title": "Lute of Ruin",
      "perk": "Nearby allies gain +1 AP on your first riff per room.",
      "hp": 23, "ap": 6, "gold": 60, "d20_bonus": 2,
      "starter_cards": ["power_chord", "heckle_hex", "dirge_hymn", "encore_dash"]
    },
    {
      "id": "feral_janitor",
      "name": "Feral Janitor",
      "title": "Cellar Mop Berserker",
      "perk": "Immune to slick floors; +2 DMG on wet or messy tiles.",
      "hp": 28, "ap": 6, "gold": 45, "d20_bonus": 1,
      "starter_cards": ["mop_sweep", "bleach_splash", "bucket_helm", "wet_floor"]
    }
  ]
})JSON";

constexpr const char kDefaultCardsJson[] = R"JSON({
  "version": 2,
  "cards": [
    {"id":"keg_slam","name":"Keg Slam","short":"6 DMG + Push 1","desc":"Hurl a brass-banded cask at a foe. Pushes target 1 tile back.","ap":2,"pow":6,"rng":1,"kind":"attack","rarity":"rare","kb":true,"aoe":false},
    {"id":"hold_my_ale","name":"Hold My Ale","short":"+5 Block","desc":"Plant your boots and brace behind stout oak until next turn.","ap":1,"pow":5,"rng":0,"kind":"defense","rarity":"uncommon","kb":false,"aoe":false},
    {"id":"tap_the_cask","name":"Tap the Cask","short":"Heal 4 HP","desc":"Chug warm tavern stout. Restores 4 HP and steadies nerves.","ap":2,"pow":4,"rng":0,"kind":"utility","rarity":"common","kb":false,"aoe":false},
    {"id":"bar_brawl","name":"Bar Brawl","short":"4 DMG Cleave","desc":"Wild haymaker hitting every adjacent enemy in reach.","ap":2,"pow":4,"rng":1,"kind":"attack","rarity":"common","kb":false,"aoe":true},

    {"id":"cursed_slug","name":"Cursed Slug","short":"6 DMG Range 3","desc":"Fire a hex-etched lead ball that ignores light cover.","ap":2,"pow":6,"rng":3,"kind":"attack","rarity":"rare","kb":false,"aoe":false},
    {"id":"hex_ricochet","name":"Hex Ricochet","short":"4 DMG Bounce","desc":"Trick shot off cellar stone striking up to two foes.","ap":2,"pow":4,"rng":3,"kind":"attack","rarity":"uncommon","kb":false,"aoe":true},
    {"id":"jinx_mark","name":"Jinx Mark","short":"+3 Next Hit","desc":"Brand a target with bad luck. Next attack deals +3 DMG.","ap":1,"pow":3,"rng":3,"kind":"utility","rarity":"common","kb":false,"aoe":false},
    {"id":"smoke_bomb","name":"Smoke Bomb","short":"+4 Dodge","desc":"Drop a sulfur pellet and slip 1 tile out of danger.","ap":1,"pow":4,"rng":0,"kind":"defense","rarity":"common","kb":false,"aoe":false},

    {"id":"pocket_sand","name":"Pocket Sand","short":"2 DMG + Blind","desc":"Fling cellar grit into eyes. Target misses next swing.","ap":1,"pow":2,"rng":2,"kind":"utility","rarity":"uncommon","kb":false,"aoe":false},
    {"id":"cheap_shot","name":"Cheap Shot","short":"7 DMG Flank","desc":"Vicious kidney jab. Deals +2 extra DMG to blinded foes.","ap":2,"pow":7,"rng":1,"kind":"attack","rarity":"rare","kb":false,"aoe":false},
    {"id":"filch_coin","name":"Filch Coin","short":"3 DMG + 8G","desc":"Slash coinpurse strings and pocket 8 unbanked gold.","ap":1,"pow":3,"rng":1,"kind":"attack","rarity":"common","kb":false,"aoe":false},
    {"id":"alley_step","name":"Alley Step","short":"Move 2 +3 Blk","desc":"Dart through shadows to a nearby tile with +3 Block.","ap":1,"pow":3,"rng":2,"kind":"defense","rarity":"common","kb":false,"aoe":false},

    {"id":"leech_jar","name":"Leech Jar","short":"4 DMG + Drain","desc":"Toss hungry medicinal leeches. Deals 4 DMG and heals 2.","ap":2,"pow":4,"rng":2,"kind":"attack","rarity":"uncommon","kb":false,"aoe":false},
    {"id":"rusty_lancet","name":"Rusty Lancet","short":"5 DMG Bleed","desc":"Surgical jab with questionable hygiene. Applies Bleed.","ap":1,"pow":5,"rng":1,"kind":"attack","rarity":"common","kb":false,"aoe":false},
    {"id":"bone_tonic","name":"Bone Tonic","short":"Heal 6 HP","desc":"Foul-tasting green syrup that knits ribs back fast.","ap":2,"pow":6,"rng":1,"kind":"utility","rarity":"rare","kb":false,"aoe":false},
    {"id":"miasma_mist","name":"Miasma Mist","short":"3 DMG Cloud","desc":"Blanket a 2x2 area in pungent herbal vapor.","ap":2,"pow":3,"rng":2,"kind":"attack","rarity":"uncommon","kb":false,"aoe":true},

    {"id":"audit_strike","name":"Audit Strike","short":"5 DMG + Lien","desc":"Slam an iron ledger into a foe and flag them for fees.","ap":2,"pow":5,"rng":1,"kind":"attack","rarity":"common","kb":false,"aoe":false},
    {"id":"seize_assets","name":"Seize Assets","short":"6 DMG + 12G","desc":"Confiscate shiny trinkets mid-fight for 12 bonus gold.","ap":2,"pow":6,"rng":1,"kind":"attack","rarity":"rare","kb":false,"aoe":false},
    {"id":"late_fee","name":"Late Fee","short":"4 DMG Range 3","desc":"Compound interest strikes from across the room.","ap":1,"pow":4,"rng":3,"kind":"attack","rarity":"uncommon","kb":false,"aoe":false},
    {"id":"bribe_guard","name":"Bribe Guard","short":"+6 Block","desc":"Toss 5 gold to distract enemies and gain +6 Block.","ap":1,"pow":6,"rng":0,"kind":"defense","rarity":"common","kb":false,"aoe":false},

    {"id":"booze_bomb","name":"Booze Bomb","short":"6 DMG Blast","desc":"Lob a lit high-proof jug that detonates in a 2x2 area.","ap":2,"pow":6,"rng":3,"kind":"attack","rarity":"rare","kb":false,"aoe":true},
    {"id":"oak_barricade","name":"Oak Barricade","short":"+6 Block","desc":"Drop a reinforced barrel wall in front of your tile.","ap":1,"pow":6,"rng":1,"kind":"defense","rarity":"uncommon","kb":false,"aoe":false},
    {"id":"yeast_eruption","name":"Yeast Eruption","short":"5 DMG + Push","desc":"Over-pressurized foam blasts foes back 1 tile.","ap":2,"pow":5,"rng":2,"kind":"attack","rarity":"rare","kb":true,"aoe":true},
    {"id":"hoop_snare","name":"Hoop Snare","short":"3 DMG + Root","desc":"Fling an iron barrel hoop to pin a monster in place.","ap":1,"pow":3,"rng":2,"kind":"utility","rarity":"common","kb":false,"aoe":false},

    {"id":"power_chord","name":"Power Chord","short":"5 DMG Cone","desc":"Crank the cursed lute to blast every foe in front.","ap":2,"pow":5,"rng":2,"kind":"attack","rarity":"rare","kb":true,"aoe":true},
    {"id":"heckle_hex","name":"Heckle Hex","short":"4 DMG + Weak","desc":"Devastating roast lowers enemy attack by 2 next turn.","ap":1,"pow":4,"rng":3,"kind":"attack","rarity":"uncommon","kb":false,"aoe":false},
    {"id":"dirge_hymn","name":"Dirge Hymn","short":"Heal 3 +2 Blk","desc":"Grim tavern ballad steadies the party's resolve.","ap":2,"pow":3,"rng":2,"kind":"utility","rarity":"common","kb":false,"aoe":true},
    {"id":"encore_dash","name":"Encore Dash","short":"+2 AP Boost","desc":"Slide across the flagstones and gain +2 AP this turn.","ap":1,"pow":2,"rng":0,"kind":"utility","rarity":"uncommon","kb":false,"aoe":false},

    {"id":"mop_sweep","name":"Mop Sweep","short":"5 DMG + Push","desc":"Wide gray-water arc shoves nearby foes back 1 tile.","ap":2,"pow":5,"rng":1,"kind":"attack","rarity":"uncommon","kb":true,"aoe":true},
    {"id":"bleach_splash","name":"Bleach Splash","short":"6 DMG Burn","desc":"Sling industrial lye across a 2-tile lane.","ap":2,"pow":6,"rng":2,"kind":"attack","rarity":"rare","kb":false,"aoe":false},
    {"id":"bucket_helm","name":"Bucket Helm","short":"+6 Block","desc":"Jam a galvanized mop pail over your head for safety.","ap":1,"pow":6,"rng":0,"kind":"defense","rarity":"common","kb":false,"aoe":false},
    {"id":"wet_floor","name":"Wet Floor","short":"3 DMG + Slip","desc":"Soak target tile. Monsters entering slip and lose turn.","ap":1,"pow":3,"rng":2,"kind":"utility","rarity":"uncommon","kb":false,"aoe":false},

    {"id":"suddenly_bees","name":"Suddenly, Bees!","short":"4 DMG Panic","desc":"Mischief: Release angry cellar hornets onto a 2x2 zone.","ap":2,"pow":4,"rng":3,"kind":"mischief","rarity":"epic","kb":false,"aoe":true},
    {"id":"buttered_floor","name":"Buttered Floor","short":"Slide + Trip","desc":"Mischief: Grease a tile so the next mover slides into traps.","ap":1,"pow":2,"rng":3,"kind":"mischief","rarity":"epic","kb":true,"aoe":false},
    {"id":"mystery_meat","name":"Mystery Meat","short":"Heal 5 or -3","desc":"Mischief: Force a hero or foe to eat tavern skewer roulette.","ap":1,"pow":5,"rng":2,"kind":"mischief","rarity":"epic","kb":false,"aoe":false},

    {"id":"hangover_fog","name":"Hangover Fog","short":"Curse: Waste","desc":"Walk of Shame Strike 1: Dead card clogging your 4-card hand.","ap":2,"pow":0,"rng":0,"kind":"curse","rarity":"cursed","kb":false,"aoe":false},
    {"id":"bar_tab_lien","name":"Bar Tab Lien","short":"Curse: -5G","desc":"Walk of Shame Strike 2: Pay 5 gold just to discard this.","ap":1,"pow":0,"rng":0,"kind":"curse","rarity":"cursed","kb":false,"aoe":false},
    {"id":"dunce_cap_hex","name":"Dunce Cap Hex","short":"Curse: -1 AP","desc":"Walk of Shame Strike 3: Glowing cap reduces max AP to 5.","ap":3,"pow":0,"rng":0,"kind":"curse","rarity":"cursed","kb":false,"aoe":false},
    {"id":"soul_debt_chain","name":"Soul-Debt Chain","short":"Curse: Debt","desc":"Walk of Shame Strike 4+: Unplayable until Penance Bounty.","ap":4,"pow":0,"rng":0,"kind":"curse","rarity":"cursed","kb":false,"aoe":false},

    {"id":"molotov_pint","name":"Molotov Pint","short":"7 DMG Burn AoE","desc":"Lob a flaming IPA bottle. Ignites wet floors for Booze Blasts!","ap":2,"pow":7,"rng":3,"kind":"attack","rarity":"rare","kb":false,"aoe":true},
    {"id":"barstool_yeet","name":"Barstool Yeet","short":"5 DMG + Push","desc":"Hurl a heavy oak stool across the room, shoving foes back.","ap":2,"pow":5,"rng":2,"kind":"attack","rarity":"uncommon","kb":true,"aoe":false},
    {"id":"headbutt_slam","name":"Drunken Headbutt","short":"8 DMG + Stun","desc":"Reckless skull-crack at melee range that stuns and shoves.","ap":2,"pow":8,"rng":1,"kind":"attack","rarity":"rare","kb":true,"aoe":false},
    {"id":"dartboard_snipe","name":"Bullseye Dart","short":"5 DMG + Mark","desc":"Pin a foe from range 3, marking them for +2 bonus damage.","ap":1,"pow":5,"rng":3,"kind":"attack","rarity":"uncommon","kb":false,"aoe":false},
    {"id":"keg_roll","name":"Rolling Cask","short":"6 DMG AoE Push","desc":"Bowl a full keg down the cellar, shoving every foe in reach.","ap":3,"pow":6,"rng":2,"kind":"attack","rarity":"epic","kb":true,"aoe":true},
    {"id":"broken_bottle","name":"Broken Bottle","short":"4 DMG Quick","desc":"Cheap 1-AP barroom jab that always gets the point across.","ap":1,"pow":4,"rng":1,"kind":"attack","rarity":"common","kb":false,"aoe":false},
    {"id":"sniper_cork","name":"Champagne Cork","short":"7 DMG Range 4","desc":"High-pressure cork shot marking targets across the cellar.","ap":2,"pow":7,"rng":4,"kind":"attack","rarity":"rare","kb":false,"aoe":false},
    {"id":"grease_fire","name":"Fryer Flare","short":"8 DMG Burn AoE","desc":"Scorching kitchen grease wave detonating soaked tiles.","ap":3,"pow":8,"rng":2,"kind":"attack","rarity":"epic","kb":false,"aoe":true},
    {"id":"bouncer_shove","name":"Velvet Rope Shove","short":"4 DMG + Push","desc":"1-AP bouncer toss ideal for pit kills and cracked walls.","ap":1,"pow":4,"rng":1,"kind":"attack","rarity":"uncommon","kb":true,"aoe":false},
    {"id":"last_call_haymaker","name":"Last Call Haymaker","short":"11 DMG Heavy","desc":"Massive 3-AP windup punch that sends monsters flying.","ap":3,"pow":11,"rng":1,"kind":"attack","rarity":"legendary","kb":true,"aoe":false},
    {"id":"double_shot","name":"Double Shot","short":"5 DMG Range 2","desc":"Quick twin-pour strike with crisp range.","ap":1,"pow":5,"rng":2,"kind":"attack","rarity":"uncommon","kb":false,"aoe":false},
    {"id":"table_flip","name":"Table Flip","short":"5 DMG AoE Push","desc":"Flip a heavy tavern table, scattering every adjacent monster.","ap":2,"pow":5,"rng":1,"kind":"attack","rarity":"rare","kb":true,"aoe":true},
    {"id":"iron_tray","name":"Iron Serving Tray","short":"+7 Block","desc":"Heavy cast-iron platter that shrugs off boss swings.","ap":2,"pow":7,"rng":0,"kind":"defense","rarity":"uncommon","kb":false,"aoe":false},
    {"id":"duck_and_cover","name":"Duck Behind Bar","short":"+5 Block","desc":"Quick 1-AP dive behind oak paneling.","ap":1,"pow":5,"rng":0,"kind":"defense","rarity":"common","kb":false,"aoe":false},
    {"id":"keg_fortress","name":"Keg Fortress","short":"+10 Block","desc":"Stack empty barrels into an impenetrable cellar bunker.","ap":2,"pow":10,"rng":0,"kind":"defense","rarity":"epic","kb":false,"aoe":false},
    {"id":"liquid_armor","name":"Liquid Armor","short":"+8 Block","desc":"Numb the pain with high-proof stout (+8 Block).","ap":2,"pow":8,"rng":0,"kind":"defense","rarity":"rare","kb":false,"aoe":false},
    {"id":"hair_of_dog","name":"Hair of the Dog","short":"Heal 5 HP","desc":"Morning-after tonic that patches up 5 HP cleanly.","ap":1,"pow":5,"rng":0,"kind":"utility","rarity":"uncommon","kb":false,"aoe":false},
    {"id":"triple_espresso","name":"Espresso Stout","short":"Heal 3 / +2 DMG","desc":"Jolt of caffeine and malt: heal 3 HP or charge +2 DMG.","ap":1,"pow":3,"rng":0,"kind":"utility","rarity":"common","kb":false,"aoe":false},
    {"id":"top_shelf_pour","name":"Top-Shelf Pour","short":"Heal 9 HP","desc":"Rare reserve whiskey restoring 9 HP in a single swig.","ap":2,"pow":9,"rng":0,"kind":"utility","rarity":"epic","kb":false,"aoe":false},
    {"id":"bar_fight_rally","name":"Tavern Rally","short":"Heal 4 / +2 DMG","desc":"Roar a drinking song to mend wounds or supercharge strikes.","ap":1,"pow":4,"rng":0,"kind":"utility","rarity":"rare","kb":false,"aoe":false},
    {"id":"loaded_dice","name":"Loaded Dice","short":"6 DMG Gamble","desc":"Flick weighted bone dice at a foe from range 3.","ap":1,"pow":6,"rng":3,"kind":"attack","rarity":"rare","kb":false,"aoe":false},
    {"id":"coin_toss_slam","name":"Heavy Coin Pouch","short":"6 DMG + Push","desc":"Swing a sack of tavern brass right into a goblin's jaw.","ap":2,"pow":6,"rng":1,"kind":"attack","rarity":"uncommon","kb":true,"aoe":false},
    {"id":"flaming_shot","name":"Flaming Shot","short":"5 DMG Burn AoE","desc":"1-AP firebreath splash perfect for lighting ale spills.","ap":1,"pow":5,"rng":2,"kind":"attack","rarity":"rare","kb":false,"aoe":true},
    {"id":"spiked_knuckles","name":"Brass Knuckles","short":"6 DMG Melee","desc":"1-AP street brawler punch with zero subtlety.","ap":1,"pow":6,"rng":1,"kind":"attack","rarity":"rare","kb":false,"aoe":false},
    {"id":"golden_stein","name":"Golden Stein","short":"+12 Block","desc":"Legendary gilded tankard that blocks almost anything.","ap":2,"pow":12,"rng":0,"kind":"defense","rarity":"legendary","kb":false,"aoe":false}
  ]
})JSON";

constexpr const char kDefaultMonstersJson[] = R"JSON({
  "version": 1,
  "monsters": [
    {"id":"cellar_rat","name":"Tipsy Cellar Rat","taunt":"Squeaks drunkenly and eyes your boots.","floor":1,"hp":10,"atk":3,"move":2,"gold":8,"boss":false},
    {"id":"goblin_bouncer","name":"Goblin Bouncer","taunt":"No shirt, no shoes, no kneecaps!","floor":1,"hp":15,"atk":4,"move":1,"gold":14,"boss":false},
    {"id":"mimic_keg","name":"Mimic Keg","taunt":"The tap handle blinks at you.","floor":1,"hp":18,"atk":5,"move":1,"gold":20,"boss":false},
    {"id":"mold_slime","name":"Brew-Vat Ooze","taunt":"Smells like expired IPA and regret.","floor":2,"hp":22,"atk":4,"move":1,"gold":18,"boss":false},
    {"id":"skelly_waiter","name":"Skeletal Busboy","taunt":"Still waiting on a 20% tip from 1492.","floor":2,"hp":19,"atk":5,"move":2,"gold":22,"boss":false},
    {"id":"guild_auditor","name":"Spectral Auditor","taunt":"Your deductions look mighty suspicious.","floor":3,"hp":26,"atk":6,"move":2,"gold":30,"boss":false},
    {"id":"grease_ogre","name":"Kitchen Grease Ogre","taunt":"Fresh meat for the fryer!","floor":3,"hp":34,"atk":7,"move":1,"gold":38,"boss":false},
    {"id":"keg_lich","name":"Lord Hops the Lich","taunt":"Last call is eternal in my cellar!","floor":1,"hp":42,"atk":8,"move":1,"gold":75,"boss":true}
  ]
})JSON";

constexpr const char kDefaultCursesJson[] = R"JSON({
  "version": 1,
  "curses": [
    {
      "strike": 1,
      "name": "Morning After",
      "card_id": "hangover_fog",
      "summary": "Wake at 50% HP, lose 15% unbanked gold, gain Hangover Fog curse.",
      "hp_pct": 50, "gold_pct": 15, "shop_pct": 0, "ap_pen": 0,
      "confiscate": false, "dunce": false, "debt": false
    },
    {
      "strike": 2,
      "name": "Black-Eye Tab",
      "card_id": "bar_tab_lien",
      "summary": "Best unequipped item seized, black-eye portrait, +25% shop prices.",
      "hp_pct": 50, "gold_pct": 15, "shop_pct": 25, "ap_pen": 0,
      "confiscate": true, "dunce": false, "debt": false
    },
    {
      "strike": 3,
      "name": "Glowing Dunce",
      "card_id": "dunce_cap_hex",
      "summary": "Glowing Dunce Cap sprite, tavern mockery, max AP cut 6 -> 5.",
      "hp_pct": 50, "gold_pct": 20, "shop_pct": 25, "ap_pen": 1,
      "confiscate": true, "dunce": true, "debt": false
    },
    {
      "strike": 4,
      "name": "Soul-Debt",
      "card_id": "soul_debt_chain",
      "summary": "Stacking Soul-Debt! Clear via Penance Bounty or Master bribe.",
      "hp_pct": 40, "gold_pct": 25, "shop_pct": 35, "ap_pen": 1,
      "confiscate": true, "dunce": true, "debt": true
    }
  ]
})JSON";

}  // namespace

const char* classesJson()  { return kDefaultClassesJson; }
const char* cardsJson()    { return kDefaultCardsJson; }
const char* monstersJson() { return kDefaultMonstersJson; }
const char* cursesJson()   { return kDefaultCursesJson; }

}  // namespace GameDataDefaults
}  // namespace sunkpint