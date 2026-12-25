/* History notes about the regions for the Notes tab (our own text, English). Unlocked when the s32 flag Location_* in the
   save is > 0, meaning the area has been visited. radar_hle.c uses the flags, menu_draw_hle.c uses the titles and text. */
#pragma once

static const struct {
    const char *flag, *title, *text;
} pero_notes[] = {
    {"Location_HopesPlateau", "Great Plateau",
     "A raised tableland walled off by sheer cliffs at the heart of Hyrule. The oldest ruins of the kingdom stand here, "
     "and it is where Link's journey begins again after a century of sleep."},
    {"Location_StartPoint", "Shrine of Resurrection",
     "An ancient Sheikah chamber built to heal the gravely wounded. Link slept here for one hundred years while the land "
     "above changed around him."},
    {"Location_TimesShrine", "Temple of Time",
     "A great temple that once held the royal family's most solemn ceremonies. Only its broken walls and the Goddess "
     "Statue remain standing."},
    {"Location_Kakariko", "Kakariko Village",
     "A quiet Sheikah village hidden between steep hills. Impa watches over it and has kept the memory of the Calamity "
     "while waiting for the hero to return."},
    {"Location_Hateno", "Hateno Village",
     "A farming village far enough east to have been spared by the Calamity. The researcher Purah works in the ancient "
     "tech lab on the hill above it."},
    {"Location_HyruleCastle", "Hyrule Castle",
     "The seat of the royal family, now wrapped in the Calamity's malice. Princess Zelda has held the beast inside these "
     "walls for a hundred years."},
    {"Location_Gerudo", "Gerudo Town",
     "A walled desert town of the Gerudo, where only women may enter. Its people honour the memory of their champion, "
     "Urbosa."},
    {"Location_Goron", "Goron City",
     "The mining city of the Gorons on the slopes of Death Mountain. Heat and lava do not stop them, and Daruk is still "
     "remembered here as a hero."},
    {"Location_WhiteZora", "Zora's Domain",
     "A city of shining stone built by the long-lived Zora. Many of its people still remember Link, and still mourn "
     "their princess, Mipha."},
    {"Location_Rito", "Rito Village",
     "A village of the winged Rito, built around a tall spire of rock in the middle of a lake. Its proudest warrior, "
     "Revali, once piloted the Divine Beast Vah Medoh."},
    {"Location_Cokiri", "Korok Forest",
     "A hidden grove deep in the Lost Woods, watched over by the Great Deku Tree. The sword that seals the darkness "
     "rests here."},
    {"Location_LostForest", "Lost Woods",
     "A forest thick with fog that turns careless travellers around. Those who follow the wind and the embers can find "
     "the way through."},
    {"Location_UMiiVillage", "Tarrey Town",
     "A new town raised from bare rock in Akkala. It grows one settler at a time, each with a name ending in \"son\"."},
    {"Location_Taura", "Lurelin Village",
     "A sleepy fishing village on the southern coast. Far from the old capital, it lives by the sea and its boats."},
    {"Location_Cohorint", "Eventide Island",
     "A lonely island off the south-eastern coast that holds an ancient trial. Those who land must survive with only "
     "what the island gives them."},
    {"Location_LakeHylia", "Lake Hylia",
     "A wide southern lake crossed by the great Bridge of Hylia. Travellers say a dragon can sometimes be seen over "
     "these waters."},
    {"Location_PowerFountain", "Spring of Power",
     "One of the sacred springs of the goddess Hylia. Zelda once prayed at such springs, seeking a power she could not "
     "yet awaken."},
    {"Location_AncientLabo", "Akkala Ancient Tech Lab",
     "A lighthouse-like laboratory in the far north-east, run by the researcher Robbie. He works to rebuild the ancient "
     "weapons that can pierce a Guardian."},
};

enum { PERO_NOTES = (int)(sizeof pero_notes / sizeof pero_notes[0]) };
