#pragma once
#include <cstdint>
#include <cstddef>
namespace planeslate {
struct TimezoneTransition { std::int64_t epoch; std::int32_t seconds_east; };
struct SetupTimezone { const char* name; const char* rule; const TimezoneTransition* transitions; std::size_t count; };
inline constexpr TimezoneTransition tz_0[] = {{-1830383032LL,0}};
inline constexpr TimezoneTransition tz_1[] = {{-1830383032LL,0}};
inline constexpr TimezoneTransition tz_2[] = {{-865305900LL,10800}};
inline constexpr TimezoneTransition tz_3[] = {{357523200LL,3600}};
inline constexpr TimezoneTransition tz_4[] = {{-865305900LL,10800}};
inline constexpr TimezoneTransition tz_5[] = {{-1830383032LL,0}};
inline constexpr TimezoneTransition tz_6[] = {{-1588465800LL,3600}};
inline constexpr TimezoneTransition tz_7[] = {{-1830383032LL,0}};
inline constexpr TimezoneTransition tz_8[] = {{157770000LL,0}};
inline constexpr TimezoneTransition tz_9[] = {{-1924999818LL,7200}};
inline constexpr TimezoneTransition tz_10[] = {{-1588465800LL,3600}};
inline constexpr TimezoneTransition tz_11[] = {{-1924999818LL,7200}};
inline constexpr TimezoneTransition tz_12[] = {{1411678800LL,7200},{1682632800LL,10800}};
inline constexpr TimezoneTransition tz_13[] = {{1560045600LL,3600},{1587261600LL,0},{1590890400LL,3600},{1618106400LL,0},{1621130400LL,3600},{1648346400LL,0},{1651975200LL,3600},{1679191200LL,0},{1682215200LL,3600},{1710036000LL,0},{1713060000LL,3600},{1740276000LL,0},{1743904800LL,3600},{1771120800LL,0},{1774144800LL,3600},{1789866000LL,0}};
inline constexpr TimezoneTransition tz_14[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_15[] = {{-1830383032LL,0}};
inline constexpr TimezoneTransition tz_16[] = {{-1830383032LL,0}};
inline constexpr TimezoneTransition tz_17[] = {{-865305900LL,10800}};
inline constexpr TimezoneTransition tz_18[] = {{-865305900LL,10800}};
inline constexpr TimezoneTransition tz_19[] = {{-1588465800LL,3600}};
inline constexpr TimezoneTransition tz_20[] = {{1560045600LL,3600},{1587261600LL,0},{1590890400LL,3600},{1618106400LL,0},{1621130400LL,3600},{1648346400LL,0},{1651975200LL,3600},{1679191200LL,0},{1682215200LL,3600},{1710036000LL,0},{1713060000LL,3600},{1740276000LL,0},{1743904800LL,3600},{1771120800LL,0},{1774144800LL,3600},{1789866000LL,0}};
inline constexpr TimezoneTransition tz_21[] = {{-1830383032LL,0}};
inline constexpr TimezoneTransition tz_22[] = {{-1924999818LL,7200}};
inline constexpr TimezoneTransition tz_23[] = {{-1924999818LL,7200}};
inline constexpr TimezoneTransition tz_24[] = {{-813805200LL,7200}};
inline constexpr TimezoneTransition tz_25[] = {{947930400LL,10800},{1612126800LL,7200}};
inline constexpr TimezoneTransition tz_26[] = {{-865305900LL,10800}};
inline constexpr TimezoneTransition tz_27[] = {{1509483600LL,7200}};
inline constexpr TimezoneTransition tz_28[] = {{-1924999818LL,7200}};
inline constexpr TimezoneTransition tz_29[] = {{-1588465800LL,3600}};
inline constexpr TimezoneTransition tz_30[] = {{-1588465800LL,3600}};
inline constexpr TimezoneTransition tz_31[] = {{-1588465800LL,3600}};
inline constexpr TimezoneTransition tz_32[] = {{-1830383032LL,0}};
inline constexpr TimezoneTransition tz_33[] = {{-1588465800LL,3600}};
inline constexpr TimezoneTransition tz_34[] = {{-1924999818LL,7200}};
inline constexpr TimezoneTransition tz_35[] = {{-1924999818LL,7200}};
inline constexpr TimezoneTransition tz_36[] = {{-1588465800LL,3600}};
inline constexpr TimezoneTransition tz_37[] = {{-1924999818LL,7200}};
inline constexpr TimezoneTransition tz_38[] = {{-813805200LL,7200}};
inline constexpr TimezoneTransition tz_39[] = {{-813805200LL,7200}};
inline constexpr TimezoneTransition tz_40[] = {{-865305900LL,10800}};
inline constexpr TimezoneTransition tz_41[] = {{63593070LL,0}};
inline constexpr TimezoneTransition tz_42[] = {{-865305900LL,10800}};
inline constexpr TimezoneTransition tz_43[] = {{321314400LL,3600}};
inline constexpr TimezoneTransition tz_44[] = {{-1588465800LL,3600}};
inline constexpr TimezoneTransition tz_45[] = {{-1830383032LL,0}};
inline constexpr TimezoneTransition tz_46[] = {{-1830383032LL,0}};
inline constexpr TimezoneTransition tz_47[] = {{-1588465800LL,3600}};
inline constexpr TimezoneTransition tz_48[] = {{1546304400LL,0}};
inline constexpr TimezoneTransition tz_49[] = {{1382659200LL,7200}};
inline constexpr TimezoneTransition tz_50[] = {{1224982800LL,3600}};
inline constexpr TimezoneTransition tz_51[] = {{1504400400LL,7200}};
inline constexpr TimezoneTransition tz_52[] = {{1173610800LL,-28800}};
inline constexpr TimezoneTransition tz_53[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_54[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_55[] = {{1361066400LL,-10800}};
inline constexpr TimezoneTransition tz_56[] = {{1237082400LL,-10800}};
inline constexpr TimezoneTransition tz_57[] = {{1205632800LL,-10800}};
inline constexpr TimezoneTransition tz_58[] = {{1237082400LL,-10800}};
inline constexpr TimezoneTransition tz_59[] = {{1205632800LL,-10800}};
inline constexpr TimezoneTransition tz_60[] = {{1205632800LL,-10800}};
inline constexpr TimezoneTransition tz_61[] = {{1205632800LL,-10800}};
inline constexpr TimezoneTransition tz_62[] = {{1205632800LL,-10800}};
inline constexpr TimezoneTransition tz_63[] = {{1205632800LL,-10800}};
inline constexpr TimezoneTransition tz_64[] = {{1205632800LL,-10800}};
inline constexpr TimezoneTransition tz_65[] = {{1255233600LL,-10800}};
inline constexpr TimezoneTransition tz_66[] = {{1237082400LL,-10800}};
inline constexpr TimezoneTransition tz_67[] = {{1205632800LL,-10800}};
inline constexpr TimezoneTransition tz_68[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_69[] = {{1570334400LL,-10800},{1584846000LL,-14400},{1601784000LL,-10800},{1616900400LL,-14400},{1633233600LL,-10800},{1648350000LL,-14400},{1664683200LL,-10800},{1679799600LL,-14400},{1696132800LL,-10800},{1711249200LL,-14400},{1728187200LL,-10800},{1728961200LL,-10800}};
inline constexpr TimezoneTransition tz_70[] = {{-1946918424LL,-18000}};
inline constexpr TimezoneTransition tz_71[] = {{1330221600LL,-10800}};
inline constexpr TimezoneTransition tz_72[] = {{1572159600LL,-21600},{1586073600LL,-18000},{1603609200LL,-21600},{1617523200LL,-18000},{1635663600LL,-21600},{1648972800LL,-18000},{1667113200LL,-21600}};
inline constexpr TimezoneTransition tz_73[] = {{338706000LL,-14400}};
inline constexpr TimezoneTransition tz_74[] = {{571197600LL,-10800}};
inline constexpr TimezoneTransition tz_75[] = {{413874000LL,-21600}};
inline constexpr TimezoneTransition tz_76[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_77[] = {{971578800LL,-14400}};
inline constexpr TimezoneTransition tz_78[] = {{729057600LL,-18000}};
inline constexpr TimezoneTransition tz_79[] = {{1173603600LL,-21600}};
inline constexpr TimezoneTransition tz_80[] = {{1173603600LL,-21600}};
inline constexpr TimezoneTransition tz_81[] = {{1550372400LL,-14400}};
inline constexpr TimezoneTransition tz_82[] = {{1422777600LL,-18000}};
inline constexpr TimezoneTransition tz_83[] = {{1462086000LL,-14400}};
inline constexpr TimezoneTransition tz_84[] = {{-71092800LL,-10800}};
inline constexpr TimezoneTransition tz_85[] = {{-1946918424LL,-18000}};
inline constexpr TimezoneTransition tz_86[] = {{1173600000LL,-18000}};
inline constexpr TimezoneTransition tz_87[] = {{1572163200LL,-25200},{1586077200LL,-21600},{1603612800LL,-25200},{1617526800LL,-21600},{1635667200LL,-25200},{1648976400LL,-21600},{1667116800LL,-21600}};
inline constexpr TimezoneTransition tz_88[] = {{1572768000LL,-25200},{1583658000LL,-21600},{1604217600LL,-25200},{1615712400LL,-21600},{1636272000LL,-25200},{1647162000LL,-21600},{1667116800LL,-21600},{1669788000LL,-25200}};
inline constexpr TimezoneTransition tz_89[] = {{700635600LL,-21600}};
inline constexpr TimezoneTransition tz_90[] = {{1567915200LL,-10800},{1586055600LL,-14400},{1599364800LL,-10800},{1617505200LL,-14400},{1630814400LL,-10800},{1648954800LL,-14400},{1662868800LL,-10800},{1680404400LL,-14400},{1693713600LL,-10800},{1712458800LL,-14400},{1725768000LL,-10800},{1742439600LL,-10800}};
inline constexpr TimezoneTransition tz_91[] = {{-68659200LL,-25200}};
inline constexpr TimezoneTransition tz_92[] = {{1550372400LL,-14400}};
inline constexpr TimezoneTransition tz_93[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_94[] = {{1572771600LL,-28800},{1583661600LL,-25200},{1604214000LL,-25200}};
inline constexpr TimezoneTransition tz_95[] = {{84013200LL,-25200}};
inline constexpr TimezoneTransition tz_96[] = {{1173603600LL,-21600}};
inline constexpr TimezoneTransition tz_97[] = {{1173596400LL,-14400}};
inline constexpr TimezoneTransition tz_98[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_99[] = {{1572768000LL,-25200},{1583658000LL,-21600},{1604217600LL,-25200},{1615712400LL,-21600},{1636272000LL,-25200},{1647162000LL,-21600},{1667721600LL,-25200},{1678611600LL,-21600},{1699171200LL,-25200},{1710061200LL,-21600},{1730620800LL,-25200},{1741510800LL,-21600},{1762070400LL,-25200},{1772960400LL,-21600},{1793520000LL,-21600}};
inline constexpr TimezoneTransition tz_100[] = {{1384056000LL,-18000}};
inline constexpr TimezoneTransition tz_101[] = {{591166800LL,-21600}};
inline constexpr TimezoneTransition tz_102[] = {{1425808800LL,-25200}};
inline constexpr TimezoneTransition tz_103[] = {{1013911200LL,-10800}};
inline constexpr TimezoneTransition tz_104[] = {{1173592800LL,-10800}};
inline constexpr TimezoneTransition tz_105[] = {{1320116400LL,-10800}};
inline constexpr TimezoneTransition tz_106[] = {{1520751600LL,-14400}};
inline constexpr TimezoneTransition tz_107[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_108[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_109[] = {{1159678800LL,-21600}};
inline constexpr TimezoneTransition tz_110[] = {{728884800LL,-18000}};
inline constexpr TimezoneTransition tz_111[] = {{701841600LL,-14400}};
inline constexpr TimezoneTransition tz_112[] = {{1173592800LL,-10800}};
inline constexpr TimezoneTransition tz_113[] = {{1352005200LL,-18000}};
inline constexpr TimezoneTransition tz_114[] = {{909302400LL,-25200}};
inline constexpr TimezoneTransition tz_115[] = {{1173596400LL,-14400}};
inline constexpr TimezoneTransition tz_116[] = {{1173600000LL,-18000}};
inline constexpr TimezoneTransition tz_117[] = {{1173596400LL,-14400}};
inline constexpr TimezoneTransition tz_118[] = {{1194159600LL,-18000}};
inline constexpr TimezoneTransition tz_119[] = {{1173600000LL,-18000}};
inline constexpr TimezoneTransition tz_120[] = {{1173596400LL,-14400}};
inline constexpr TimezoneTransition tz_121[] = {{1194159600LL,-18000}};
inline constexpr TimezoneTransition tz_122[] = {{1173600000LL,-14400}};
inline constexpr TimezoneTransition tz_123[] = {{1173603600LL,-21600}};
inline constexpr TimezoneTransition tz_124[] = {{1173596400LL,-14400}};
inline constexpr TimezoneTransition tz_125[] = {{436341600LL,-18000}};
inline constexpr TimezoneTransition tz_126[] = {{1173610800LL,-28800}};
inline constexpr TimezoneTransition tz_127[] = {{1173596400LL,-14400}};
inline constexpr TimezoneTransition tz_128[] = {{1173596400LL,-14400}};
inline constexpr TimezoneTransition tz_129[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_130[] = {{-1192307244LL,-14400}};
inline constexpr TimezoneTransition tz_131[] = {{765172800LL,-18000}};
inline constexpr TimezoneTransition tz_132[] = {{1173607200LL,-25200}};
inline constexpr TimezoneTransition tz_133[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_134[] = {{1013911200LL,-10800}};
inline constexpr TimezoneTransition tz_135[] = {{1159682400LL,-21600}};
inline constexpr TimezoneTransition tz_136[] = {{761713200LL,-14400}};
inline constexpr TimezoneTransition tz_137[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_138[] = {{338958000LL,-14400}};
inline constexpr TimezoneTransition tz_139[] = {{1262325600LL,-21600}};
inline constexpr TimezoneTransition tz_140[] = {{1572163200LL,-25200},{1586077200LL,-21600},{1603612800LL,-25200},{1617526800LL,-21600},{1635667200LL,-25200},{1648976400LL,-21600},{1667116800LL,-25200}};
inline constexpr TimezoneTransition tz_141[] = {{1173600000LL,-18000}};
inline constexpr TimezoneTransition tz_142[] = {{1572159600LL,-21600},{1586073600LL,-18000},{1603609200LL,-21600},{1617523200LL,-18000},{1635663600LL,-21600},{1648972800LL,-18000},{1667113200LL,-21600}};
inline constexpr TimezoneTransition tz_143[] = {{1547978400LL,-32400}};
inline constexpr TimezoneTransition tz_144[] = {{1572159600LL,-21600},{1586073600LL,-18000},{1603609200LL,-21600},{1617523200LL,-18000},{1635663600LL,-21600},{1648972800LL,-18000},{1667113200LL,-21600}};
inline constexpr TimezoneTransition tz_145[] = {{1173589200LL,-7200}};
inline constexpr TimezoneTransition tz_146[] = {{1167624000LL,-14400}};
inline constexpr TimezoneTransition tz_147[] = {{1572159600LL,-21600},{1586073600LL,-18000},{1603609200LL,-21600},{1617523200LL,-18000},{1635663600LL,-21600},{1648972800LL,-18000},{1667113200LL,-21600}};
inline constexpr TimezoneTransition tz_148[] = {{1425787200LL,-10800}};
inline constexpr TimezoneTransition tz_149[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_150[] = {{1173596400LL,-14400}};
inline constexpr TimezoneTransition tz_151[] = {{1173596400LL,-14400}};
inline constexpr TimezoneTransition tz_152[] = {{1173610800LL,-28800}};
inline constexpr TimezoneTransition tz_153[] = {{1013907600LL,-7200}};
inline constexpr TimezoneTransition tz_154[] = {{1289116800LL,-21600}};
inline constexpr TimezoneTransition tz_155[] = {{1173600000LL,-18000}};
inline constexpr TimezoneTransition tz_156[] = {{1173600000LL,-18000}};
inline constexpr TimezoneTransition tz_157[] = {{1572138000LL,-10800},{1585443600LL,-7200},{1603587600LL,-10800},{1616893200LL,-7200},{1635642000LL,-10800},{1648342800LL,-7200},{1667091600LL,-10800},{1679792400LL,-7200},{1698541200LL,-7200}};
inline constexpr TimezoneTransition tz_158[] = {{1572768000LL,-25200},{1583658000LL,-21600},{1604217600LL,-25200},{1615712400LL,-21600},{1636272000LL,-25200},{1647162000LL,-21600},{1667116800LL,-21600},{1669788000LL,-21600}};
inline constexpr TimezoneTransition tz_159[] = {{-1946918424LL,-18000}};
inline constexpr TimezoneTransition tz_160[] = {{465449400LL,-10800}};
inline constexpr TimezoneTransition tz_161[] = {{-68659200LL,-25200}};
inline constexpr TimezoneTransition tz_162[] = {{1489302000LL,-14400}};
inline constexpr TimezoneTransition tz_163[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_164[] = {{571201200LL,-14400}};
inline constexpr TimezoneTransition tz_165[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_166[] = {{1480820400LL,-10800}};
inline constexpr TimezoneTransition tz_167[] = {{1173600000LL,-18000}};
inline constexpr TimezoneTransition tz_168[] = {{1013911200LL,-10800}};
inline constexpr TimezoneTransition tz_169[] = {{-305737200LL,-21600}};
inline constexpr TimezoneTransition tz_170[] = {{1384056000LL,-18000}};
inline constexpr TimezoneTransition tz_171[] = {{1214280000LL,-10800}};
inline constexpr TimezoneTransition tz_172[] = {{1567915200LL,-10800},{1586055600LL,-14400},{1599364800LL,-10800},{1617505200LL,-14400},{1630814400LL,-10800},{1648954800LL,-14400},{1662868800LL,-10800},{1680404400LL,-14400}};
inline constexpr TimezoneTransition tz_173[] = {{975823200LL,-14400}};
inline constexpr TimezoneTransition tz_174[] = {{1550368800LL,-10800}};
inline constexpr TimezoneTransition tz_175[] = {{1173610800LL,-28800}};
inline constexpr TimezoneTransition tz_176[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_177[] = {{1320114600LL,-9000}};
inline constexpr TimezoneTransition tz_178[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_179[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_180[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_181[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_182[] = {{73472400LL,-21600}};
inline constexpr TimezoneTransition tz_183[] = {{1154926800LL,-21600}};
inline constexpr TimezoneTransition tz_184[] = {{1173592800LL,-10800}};
inline constexpr TimezoneTransition tz_185[] = {{1262332800LL,-28800}};
inline constexpr TimezoneTransition tz_186[] = {{1173596400LL,-14400}};
inline constexpr TimezoneTransition tz_187[] = {{-765399600LL,-14400}};
inline constexpr TimezoneTransition tz_188[] = {{1572771600LL,-28800},{1583661600LL,-25200},{1604221200LL,-28800},{1615716000LL,-25200},{1636275600LL,-28800},{1647165600LL,-25200},{1667725200LL,-28800},{1678615200LL,-25200},{1699174800LL,-28800},{1710064800LL,-25200},{1730624400LL,-28800},{1741514400LL,-25200},{1762074000LL,-28800},{1772964000LL,-25200},{1793523600LL,-25200}};
inline constexpr TimezoneTransition tz_189[] = {{1572771600LL,-28800},{1583661600LL,-25200},{1604214000LL,-25200}};
inline constexpr TimezoneTransition tz_190[] = {{1173600000LL,-18000}};
inline constexpr TimezoneTransition tz_191[] = {{1173610800LL,-28800}};
inline constexpr TimezoneTransition tz_192[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_193[] = {{-719636812LL,10800}};
inline constexpr TimezoneTransition tz_194[] = {{1099166400LL,21600},{1709229600LL,18000}};
inline constexpr TimezoneTransition tz_195[] = {{1571954400LL,7200},{1585260000LL,10800},{1604008800LL,7200},{1616709600LL,10800},{1635458400LL,7200},{1645740000LL,10800},{1666908000LL,10800}};
inline constexpr TimezoneTransition tz_196[] = {{1301151600LL,43200}};
inline constexpr TimezoneTransition tz_197[] = {{1099173600LL,18000}};
inline constexpr TimezoneTransition tz_198[] = {{1099170000LL,18000}};
inline constexpr TimezoneTransition tz_199[] = {{695772000LL,18000}};
inline constexpr TimezoneTransition tz_200[] = {{1099173600LL,18000}};
inline constexpr TimezoneTransition tz_201[] = {{1191196800LL,10800}};
inline constexpr TimezoneTransition tz_202[] = {{76190400LL,10800}};
inline constexpr TimezoneTransition tz_203[] = {{1445731200LL,14400}};
inline constexpr TimezoneTransition tz_204[] = {{-1570084924LL,25200}};
inline constexpr TimezoneTransition tz_205[] = {{1459022400LL,25200}};
inline constexpr TimezoneTransition tz_206[] = {{922572000LL,10800}};
inline constexpr TimezoneTransition tz_207[] = {{1123783200LL,21600}};
inline constexpr TimezoneTransition tz_208[] = {{-767005200LL,28800}};
inline constexpr TimezoneTransition tz_209[] = {{1459015200LL,32400}};
inline constexpr TimezoneTransition tz_210[] = {{1145039400LL,19800}};
inline constexpr TimezoneTransition tz_211[] = {{1571950800LL,7200},{1585260000LL,10800},{1604005200LL,7200},{1616709600LL,10800},{1635454800LL,7200},{1648159200LL,10800},{1666904400LL,10800}};
inline constexpr TimezoneTransition tz_212[] = {{1262278800LL,21600}};
inline constexpr TimezoneTransition tz_213[] = {{969120000LL,32400}};
inline constexpr TimezoneTransition tz_214[] = {{-1577936472LL,14400}};
inline constexpr TimezoneTransition tz_215[] = {{684363600LL,18000}};
inline constexpr TimezoneTransition tz_216[] = {{1509238800LL,7200}};
inline constexpr TimezoneTransition tz_217[] = {{1572037200LL,7200},{1585346400LL,10800},{1603490400LL,7200},{1616796000LL,10800},{1635458400LL,7200},{1648332000LL,10800},{1666998000LL,7200},{1682726400LL,10800},{1698447600LL,7200},{1713571200LL,10800},{1729897200LL,7200},{1744416000LL,10800},{1761346800LL,7200},{1774656000LL,10800},{1792796400LL,7200},{1806105600LL,10800},{1824850800LL,7200},{1837555200LL,10800},{1856300400LL,7200},{1869004800LL,10800},{1887750000LL,7200},{1901059200LL,10800},{1919199600LL,7200},{1932508800LL,10800},{1950649200LL,7200},{1963958400LL,10800},{1982703600LL,7200},{1995408000LL,10800},{2014153200LL,7200},{2026857600LL,10800},{2045602800LL,7200},{2058307200LL,10800},{2077052400LL,7200},{2090361600LL,10800},{2107897200LL,7200},{2121811200LL,10800},{2138742000LL,7200},{2153260800LL,10800},{2168982000LL,7200},{2184710400LL,10800},{2199826800LL,7200},{2216160000LL,10800},{2230066800LL,7200},{2234304000LL,10800},{2234905200LL,7200},{2248214400LL,10800},{2260911600LL,7200},{2264544000LL,10800},{2266354800LL,7200},{2279664000LL,10800},{2291756400LL,7200},{2295388800LL,10800},{2297804400LL,7200},{2311113600LL,10800},{2321996400LL,7200},{2326233600LL,10800},{2329254000LL,7200},{2342563200LL,10800},{2352841200LL,7200},{2356473600LL,10800},{2361308400LL,7200},{2374012800LL,10800},{2383686000LL,7200},{2387318400LL,10800},{2392758000LL,7200},{2405462400LL,10800},{2413926000LL,7200},{2418163200LL,10800},{2424207600LL,7200},{2437516800LL,10800},{2444770800LL,7200},{2448403200LL,10800},{2455657200LL,7200},{2468966400LL,10800},{2475010800LL,7200},{2479248000LL,10800},{2487106800LL,7200},{2500416000LL,10800},{2505855600LL,7200},{2509488000LL,10800},{2519161200LL,7200},{2531865600LL,10800},{2536700400LL,7200},{2540332800LL,10800},{2550610800LL,7200},{2563315200LL,10800},{2566940400LL,7200},{2571177600LL,10800},{2582060400LL,7200},{2595369600LL,10800},{2597785200LL,7200},{2601417600LL,10800},{2613510000LL,7200},{2626819200LL,10800},{2628025200LL,7200},{2632262400LL,10800},{2644959600LL,7200},{2658268800LL,10800},{2658870000LL,7200},{2663107200LL,10800},{2676409200LL,7200},{2693347200LL,10800},{2708463600LL,7200},{2724192000LL,10800},{2739913200LL,7200},{2754432000LL,10800},{2771362800LL,7200},{2785276800LL,10800},{2802812400LL,7200},{2816121600LL,10800},{2834262000LL,7200},{2847571200LL,10800},{2866316400LL,7200},{2879020800LL,10800},{2897766000LL,7200},{2910470400LL,10800},{2929215600LL,7200},{2941920000LL,10800},{2960665200LL,7200},{2973974400LL,10800},{2992114800LL,7200},{3005424000LL,10800},{3023564400LL,7200},{3036873600LL,10800},{3055618800LL,7200},{3068323200LL,10800},{3087068400LL,7200},{3099772800LL,10800},{3117913200LL,7200},{3131827200LL,10800},{3148758000LL,7200},{3163276800LL,10800},{3179602800LL,7200},{3194726400LL,10800},{3209842800LL,7200},{3226176000LL,10800},{3240687600LL,7200},{3244320000LL,10800},{3244921200LL,7200},{3257625600LL,10800},{3271532400LL,7200},{3275164800LL,10800},{3276370800LL,7200},{3289075200LL,10800},{3301772400LL,7200},{3306009600LL,10800},{3307820400LL,7200},{3321129600LL,10800},{3332617200LL,7200},{3336249600LL,10800},{3339270000LL,7200},{3352579200LL,10800},{3362857200LL,7200},{3367094400LL,10800},{3370719600LL,7200},{3384028800LL,10800},{3393702000LL,7200},{3397939200LL,10800},{3402774000LL,7200},{3415478400LL,10800},{3424546800LL,7200},{3428179200LL,10800},{3434223600LL,7200},{3446928000LL,10800},{3454786800LL,7200},{3459024000LL,10800},{3465673200LL,7200},{3478982400LL,10800},{3485631600LL,7200},{3489264000LL,10800},{3497122800LL,7200},{3510432000LL,10800},{3516476400LL,7200},{3520108800LL,10800},{3528572400LL,7200},{3541881600LL,10800},{3546716400LL,7200},{3550953600LL,10800},{3560022000LL,7200},{3573331200LL,10800},{3577561200LL,7200},{3581193600LL,10800},{3592076400LL,7200},{3604780800LL,10800},{3607801200LL,7200},{3612038400LL,10800},{3623526000LL,7200},{3636230400LL,10800},{3638646000LL,7200},{3642883200LL,10800},{3654975600LL,7200},{3668284800LL,10800},{3669490800LL,7200},{3673123200LL,10800},{3686425200LL,7200}};
inline constexpr TimezoneTransition tz_218[] = {{1572037200LL,7200},{1585346400LL,10800},{1603490400LL,7200},{1616796000LL,10800},{1635458400LL,7200},{1648332000LL,10800},{1666998000LL,7200},{1682726400LL,10800},{1698447600LL,7200},{1713571200LL,10800},{1729897200LL,7200},{1744416000LL,10800},{1761346800LL,7200},{1774656000LL,10800},{1792796400LL,7200},{1806105600LL,10800},{1824850800LL,7200},{1837555200LL,10800},{1856300400LL,7200},{1869004800LL,10800},{1887750000LL,7200},{1901059200LL,10800},{1919199600LL,7200},{1932508800LL,10800},{1950649200LL,7200},{1963958400LL,10800},{1982703600LL,7200},{1995408000LL,10800},{2014153200LL,7200},{2026857600LL,10800},{2045602800LL,7200},{2058307200LL,10800},{2077052400LL,7200},{2090361600LL,10800},{2107897200LL,7200},{2121811200LL,10800},{2138742000LL,7200},{2153260800LL,10800},{2168982000LL,7200},{2184710400LL,10800},{2199826800LL,7200},{2216160000LL,10800},{2230066800LL,7200},{2234304000LL,10800},{2234905200LL,7200},{2248214400LL,10800},{2260911600LL,7200},{2264544000LL,10800},{2266354800LL,7200},{2279664000LL,10800},{2291756400LL,7200},{2295388800LL,10800},{2297804400LL,7200},{2311113600LL,10800},{2321996400LL,7200},{2326233600LL,10800},{2329254000LL,7200},{2342563200LL,10800},{2352841200LL,7200},{2356473600LL,10800},{2361308400LL,7200},{2374012800LL,10800},{2383686000LL,7200},{2387318400LL,10800},{2392758000LL,7200},{2405462400LL,10800},{2413926000LL,7200},{2418163200LL,10800},{2424207600LL,7200},{2437516800LL,10800},{2444770800LL,7200},{2448403200LL,10800},{2455657200LL,7200},{2468966400LL,10800},{2475010800LL,7200},{2479248000LL,10800},{2487106800LL,7200},{2500416000LL,10800},{2505855600LL,7200},{2509488000LL,10800},{2519161200LL,7200},{2531865600LL,10800},{2536700400LL,7200},{2540332800LL,10800},{2550610800LL,7200},{2563315200LL,10800},{2566940400LL,7200},{2571177600LL,10800},{2582060400LL,7200},{2595369600LL,10800},{2597785200LL,7200},{2601417600LL,10800},{2613510000LL,7200},{2626819200LL,10800},{2628025200LL,7200},{2632262400LL,10800},{2644959600LL,7200},{2658268800LL,10800},{2658870000LL,7200},{2663107200LL,10800},{2676409200LL,7200},{2693347200LL,10800},{2708463600LL,7200},{2724192000LL,10800},{2739913200LL,7200},{2754432000LL,10800},{2771362800LL,7200},{2785276800LL,10800},{2802812400LL,7200},{2816121600LL,10800},{2834262000LL,7200},{2847571200LL,10800},{2866316400LL,7200},{2879020800LL,10800},{2897766000LL,7200},{2910470400LL,10800},{2929215600LL,7200},{2941920000LL,10800},{2960665200LL,7200},{2973974400LL,10800},{2992114800LL,7200},{3005424000LL,10800},{3023564400LL,7200},{3036873600LL,10800},{3055618800LL,7200},{3068323200LL,10800},{3087068400LL,7200},{3099772800LL,10800},{3117913200LL,7200},{3131827200LL,10800},{3148758000LL,7200},{3163276800LL,10800},{3179602800LL,7200},{3194726400LL,10800},{3209842800LL,7200},{3226176000LL,10800},{3240687600LL,7200},{3244320000LL,10800},{3244921200LL,7200},{3257625600LL,10800},{3271532400LL,7200},{3275164800LL,10800},{3276370800LL,7200},{3289075200LL,10800},{3301772400LL,7200},{3306009600LL,10800},{3307820400LL,7200},{3321129600LL,10800},{3332617200LL,7200},{3336249600LL,10800},{3339270000LL,7200},{3352579200LL,10800},{3362857200LL,7200},{3367094400LL,10800},{3370719600LL,7200},{3384028800LL,10800},{3393702000LL,7200},{3397939200LL,10800},{3402774000LL,7200},{3415478400LL,10800},{3424546800LL,7200},{3428179200LL,10800},{3434223600LL,7200},{3446928000LL,10800},{3454786800LL,7200},{3459024000LL,10800},{3465673200LL,7200},{3478982400LL,10800},{3485631600LL,7200},{3489264000LL,10800},{3497122800LL,7200},{3510432000LL,10800},{3516476400LL,7200},{3520108800LL,10800},{3528572400LL,7200},{3541881600LL,10800},{3546716400LL,7200},{3550953600LL,10800},{3560022000LL,7200},{3573331200LL,10800},{3577561200LL,7200},{3581193600LL,10800},{3592076400LL,7200},{3604780800LL,10800},{3607801200LL,7200},{3612038400LL,10800},{3623526000LL,7200},{3636230400LL,10800},{3638646000LL,7200},{3642883200LL,10800},{3654975600LL,7200},{3668284800LL,10800},{3669490800LL,7200},{3673123200LL,10800},{3686425200LL,7200}};
inline constexpr TimezoneTransition tz_219[] = {{171820800LL,25200}};
inline constexpr TimezoneTransition tz_220[] = {{309292200LL,28800}};
inline constexpr TimezoneTransition tz_221[] = {{1474646400LL,25200}};
inline constexpr TimezoneTransition tz_222[] = {{1414256400LL,28800}};
inline constexpr TimezoneTransition tz_223[] = {{-189415800LL,25200}};
inline constexpr TimezoneTransition tz_224[] = {{-189423000LL,32400}};
inline constexpr TimezoneTransition tz_225[] = {{1364515200LL,10800}};
inline constexpr TimezoneTransition tz_226[] = {{-788932800LL,16200}};
inline constexpr TimezoneTransition tz_227[] = {{1301151600LL,43200}};
inline constexpr TimezoneTransition tz_228[] = {{1257012000LL,18000}};
inline constexpr TimezoneTransition tz_229[] = {{504901800LL,20700}};
inline constexpr TimezoneTransition tz_230[] = {{-764145000LL,19800}};
inline constexpr TimezoneTransition tz_231[] = {{1414260000LL,25200}};
inline constexpr TimezoneTransition tz_232[] = {{378662400LL,28800}};
inline constexpr TimezoneTransition tz_233[] = {{-767005200LL,28800}};
inline constexpr TimezoneTransition tz_234[] = {{-719636812LL,10800}};
inline constexpr TimezoneTransition tz_235[] = {{309292200LL,28800}};
inline constexpr TimezoneTransition tz_236[] = {{1461427200LL,39600}};
inline constexpr TimezoneTransition tz_237[] = {{-766054800LL,28800}};
inline constexpr TimezoneTransition tz_238[] = {{649177200LL,28800}};
inline constexpr TimezoneTransition tz_239[] = {{-1577936472LL,14400}};
inline constexpr TimezoneTransition tz_240[] = {{904597200LL,10800}};
inline constexpr TimezoneTransition tz_241[] = {{1301169600LL,25200}};
inline constexpr TimezoneTransition tz_242[] = {{1469304000LL,25200}};
inline constexpr TimezoneTransition tz_243[] = {{1414263600LL,21600}};
inline constexpr TimezoneTransition tz_244[] = {{1099173600LL,18000}};
inline constexpr TimezoneTransition tz_245[] = {{-1570084924LL,25200}};
inline constexpr TimezoneTransition tz_246[] = {{567964800LL,25200}};
inline constexpr TimezoneTransition tz_247[] = {{1525446000LL,32400}};
inline constexpr TimezoneTransition tz_248[] = {{76190400LL,10800}};
inline constexpr TimezoneTransition tz_249[] = {{1099170000LL,21600},{1709229600LL,18000}};
inline constexpr TimezoneTransition tz_250[] = {{1545328800LL,18000}};
inline constexpr TimezoneTransition tz_251[] = {{-719636812LL,10800}};
inline constexpr TimezoneTransition tz_252[] = {{1459008000LL,39600}};
inline constexpr TimezoneTransition tz_253[] = {{686091600LL,18000}};
inline constexpr TimezoneTransition tz_254[] = {{592333200LL,32400}};
inline constexpr TimezoneTransition tz_255[] = {{684867600LL,28800}};
inline constexpr TimezoneTransition tz_256[] = {{378662400LL,28800}};
inline constexpr TimezoneTransition tz_257[] = {{307551600LL,28800}};
inline constexpr TimezoneTransition tz_258[] = {{686091600LL,18000}};
inline constexpr TimezoneTransition tz_259[] = {{1111878000LL,14400}};
inline constexpr TimezoneTransition tz_260[] = {{1569094200LL,12600},{1584736200LL,16200},{1600630200LL,12600},{1616358600LL,16200},{1632252600LL,12600},{1647894600LL,16200},{1663788600LL,12600}};
inline constexpr TimezoneTransition tz_261[] = {{560025000LL,21600}};
inline constexpr TimezoneTransition tz_262[] = {{-577962000LL,32400}};
inline constexpr TimezoneTransition tz_263[] = {{1464465600LL,25200}};
inline constexpr TimezoneTransition tz_264[] = {{1474642800LL,28800}};
inline constexpr TimezoneTransition tz_265[] = {{-1325483420LL,21600}};
inline constexpr TimezoneTransition tz_266[] = {{-1570084924LL,25200}};
inline constexpr TimezoneTransition tz_267[] = {{1414249200LL,36000}};
inline constexpr TimezoneTransition tz_268[] = {{1414252800LL,32400}};
inline constexpr TimezoneTransition tz_269[] = {{-778410000LL,23400}};
inline constexpr TimezoneTransition tz_270[] = {{1414267200LL,18000}};
inline constexpr TimezoneTransition tz_271[] = {{1319925600LL,14400}};
inline constexpr TimezoneTransition tz_272[] = {{828234000LL,0}};
inline constexpr TimezoneTransition tz_273[] = {{1173592800LL,-10800}};
inline constexpr TimezoneTransition tz_274[] = {{828234000LL,3600}};
inline constexpr TimezoneTransition tz_275[] = {{186120000LL,-3600}};
inline constexpr TimezoneTransition tz_276[] = {{828234000LL,3600}};
inline constexpr TimezoneTransition tz_277[] = {{828234000LL,3600}};
inline constexpr TimezoneTransition tz_278[] = {{-1830383032LL,0}};
inline constexpr TimezoneTransition tz_279[] = {{-2524512832LL,-7200}};
inline constexpr TimezoneTransition tz_280[] = {{-1830383032LL,0}};
inline constexpr TimezoneTransition tz_281[] = {{1283666400LL,-10800}};
inline constexpr TimezoneTransition tz_282[] = {{1207413000LL,34200}};
inline constexpr TimezoneTransition tz_283[] = {{699379200LL,36000}};
inline constexpr TimezoneTransition tz_284[] = {{1207413000LL,34200}};
inline constexpr TimezoneTransition tz_285[] = {{-813223800LL,34200}};
inline constexpr TimezoneTransition tz_286[] = {{1191686400LL,39600}};
inline constexpr TimezoneTransition tz_287[] = {{1207411200LL,36000}};
inline constexpr TimezoneTransition tz_288[] = {{1238263200LL,28800}};
inline constexpr TimezoneTransition tz_289[] = {{1207411200LL,36000}};
inline constexpr TimezoneTransition tz_291[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_292[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_293[] = {{1459033200LL,14400}};
inline constexpr TimezoneTransition tz_294[] = {{828234000LL,10800}};
inline constexpr TimezoneTransition tz_295[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_296[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_297[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_298[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_299[] = {{852069600LL,7200}};
inline constexpr TimezoneTransition tz_300[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_301[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_302[] = {{1572134400LL,7200},{1585440000LL,10800},{1603584000LL,7200},{1616889600LL,10800},{1635638400LL,7200},{1640988000LL,7200}};
inline constexpr TimezoneTransition tz_303[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_304[] = {{828234000LL,3600}};
inline constexpr TimezoneTransition tz_305[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_306[] = {{820454400LL,0}};
inline constexpr TimezoneTransition tz_307[] = {{828234000LL,10800}};
inline constexpr TimezoneTransition tz_308[] = {{820454400LL,0}};
inline constexpr TimezoneTransition tz_309[] = {{1473195600LL,10800}};
inline constexpr TimezoneTransition tz_310[] = {{820454400LL,0}};
inline constexpr TimezoneTransition tz_311[] = {{1414278000LL,7200}};
inline constexpr TimezoneTransition tz_312[] = {{1414274400LL,10800}};
inline constexpr TimezoneTransition tz_313[] = {{831934800LL,10800}};
inline constexpr TimezoneTransition tz_314[] = {{828234000LL,3600}};
inline constexpr TimezoneTransition tz_315[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_316[] = {{820454400LL,0}};
inline constexpr TimezoneTransition tz_317[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_318[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_319[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_320[] = {{828234000LL,10800}};
inline constexpr TimezoneTransition tz_321[] = {{1301184000LL,10800}};
inline constexpr TimezoneTransition tz_322[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_323[] = {{1414274400LL,10800}};
inline constexpr TimezoneTransition tz_324[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_325[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_326[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_327[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_328[] = {{978386400LL,7200}};
inline constexpr TimezoneTransition tz_329[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_330[] = {{1301180400LL,14400}};
inline constexpr TimezoneTransition tz_331[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_332[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_333[] = {{1480806000LL,14400}};
inline constexpr TimezoneTransition tz_334[] = {{1414274400LL,10800}};
inline constexpr TimezoneTransition tz_335[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_336[] = {{852069600LL,7200}};
inline constexpr TimezoneTransition tz_337[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_338[] = {{1014242400LL,7200}};
inline constexpr TimezoneTransition tz_339[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_340[] = {{1459033200LL,14400}};
inline constexpr TimezoneTransition tz_341[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_342[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_343[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_344[] = {{1041372000LL,7200}};
inline constexpr TimezoneTransition tz_345[] = {{1540681200LL,14400},{1609020000LL,10800}};
inline constexpr TimezoneTransition tz_346[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_347[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_348[] = {{828234000LL,7200}};
inline constexpr TimezoneTransition tz_349[] = {{-865305900LL,10800}};
inline constexpr TimezoneTransition tz_350[] = {{820436400LL,21600}};
inline constexpr TimezoneTransition tz_351[] = {{-1570084924LL,25200}};
inline constexpr TimezoneTransition tz_352[] = {{-778410000LL,23400}};
inline constexpr TimezoneTransition tz_353[] = {{-865305900LL,10800}};
inline constexpr TimezoneTransition tz_354[] = {{-315636840LL,18000}};
inline constexpr TimezoneTransition tz_355[] = {{-1577936472LL,14400}};
inline constexpr TimezoneTransition tz_356[] = {{-315636840LL,18000}};
inline constexpr TimezoneTransition tz_357[] = {{1238274000LL,14400}};
inline constexpr TimezoneTransition tz_358[] = {{-865305900LL,10800}};
inline constexpr TimezoneTransition tz_359[] = {{-1577936472LL,14400}};
inline constexpr TimezoneTransition tz_360[] = {{1569679200LL,50400},{1586008800LL,46800},{1601128800LL,50400},{1617458400LL,46800}};
inline constexpr TimezoneTransition tz_361[] = {{1191074400LL,46800}};
inline constexpr TimezoneTransition tz_362[] = {{1419696000LL,39600}};
inline constexpr TimezoneTransition tz_363[] = {{1191074400LL,49500}};
inline constexpr TimezoneTransition tz_364[] = {{-2366790512LL,36000}};
inline constexpr TimezoneTransition tz_365[] = {{1567915200LL,-18000},{1586055600LL,-21600},{1599364800LL,-18000},{1617505200LL,-21600},{1630814400LL,-18000},{1648954800LL,-21600},{1662868800LL,-18000},{1680404400LL,-21600}};
inline constexpr TimezoneTransition tz_366[] = {{727790400LL,39600}};
inline constexpr TimezoneTransition tz_367[] = {{1325242800LL,46800}};
inline constexpr TimezoneTransition tz_368[] = {{1573308000LL,46800},{1578751200LL,43200},{1608386400LL,46800},{1610805600LL,43200}};
inline constexpr TimezoneTransition tz_369[] = {{-2177494324LL,43200}};
inline constexpr TimezoneTransition tz_370[] = {{728888400LL,-21600}};
inline constexpr TimezoneTransition tz_371[] = {{-1806678012LL,-32400}};
inline constexpr TimezoneTransition tz_372[] = {{-1806748788LL,39600}};
inline constexpr TimezoneTransition tz_373[] = {{977493600LL,36000}};
inline constexpr TimezoneTransition tz_374[] = {{-712150200LL,-36000}};
inline constexpr TimezoneTransition tz_375[] = {{788868000LL,50400}};
inline constexpr TimezoneTransition tz_376[] = {{915105600LL,39600}};
inline constexpr TimezoneTransition tz_377[] = {{745934400LL,43200}};
inline constexpr TimezoneTransition tz_378[] = {{-2177494324LL,43200}};
inline constexpr TimezoneTransition tz_379[] = {{-1806676920LL,-34200}};
inline constexpr TimezoneTransition tz_380[] = {{287418600LL,43200}};
inline constexpr TimezoneTransition tz_381[] = {{-173623200LL,-39600}};
inline constexpr TimezoneTransition tz_382[] = {{1561899600LL,39600}};
inline constexpr TimezoneTransition tz_383[] = {{857228400LL,39600}};
inline constexpr TimezoneTransition tz_384[] = {{-1861879032LL,-39600}};
inline constexpr TimezoneTransition tz_385[] = {{-2177485076LL,32400}};
inline constexpr TimezoneTransition tz_386[] = {{893665800LL,-28800}};
inline constexpr TimezoneTransition tz_387[] = {{-1806748788LL,39600}};
inline constexpr TimezoneTransition tz_388[] = {{-2366790512LL,36000}};
inline constexpr TimezoneTransition tz_389[] = {{667992600LL,-36000}};
inline constexpr TimezoneTransition tz_390[] = {{977493600LL,36000}};
inline constexpr TimezoneTransition tz_391[] = {{-1806674504LL,-36000}};
inline constexpr TimezoneTransition tz_392[] = {{-2177494324LL,43200}};
inline constexpr TimezoneTransition tz_393[] = {{1484398800LL,46800}};
inline constexpr TimezoneTransition tz_394[] = {{-2177494324LL,43200}};
inline constexpr SetupTimezone setup_timezones[] = {
{"Africa/Abidjan","GMT0",tz_0,1},
{"Africa/Accra","GMT0",tz_1,1},
{"Africa/Addis_Ababa","EAT-3",tz_2,1},
{"Africa/Algiers","CET-1",tz_3,1},
{"Africa/Asmara","EAT-3",tz_4,1},
{"Africa/Bamako","GMT0",tz_5,1},
{"Africa/Bangui","WAT-1",tz_6,1},
{"Africa/Banjul","GMT0",tz_7,1},
{"Africa/Bissau","GMT0",tz_8,1},
{"Africa/Blantyre","CAT-2",tz_9,1},
{"Africa/Brazzaville","WAT-1",tz_10,1},
{"Africa/Bujumbura","CAT-2",tz_11,1},
{"Africa/Cairo","EET-2EEST,M4.5.5/0,M10.5.4/24",tz_12,2},
{"Africa/Casablanca","<+00>0",tz_13,16},
{"Africa/Ceuta","CET-1CEST,M3.5.0,M10.5.0/3",tz_14,1},
{"Africa/Conakry","GMT0",tz_15,1},
{"Africa/Dakar","GMT0",tz_16,1},
{"Africa/Dar_es_Salaam","EAT-3",tz_17,1},
{"Africa/Djibouti","EAT-3",tz_18,1},
{"Africa/Douala","WAT-1",tz_19,1},
{"Africa/El_Aaiun","<+00>0",tz_20,16},
{"Africa/Freetown","GMT0",tz_21,1},
{"Africa/Gaborone","CAT-2",tz_22,1},
{"Africa/Harare","CAT-2",tz_23,1},
{"Africa/Johannesburg","SAST-2",tz_24,1},
{"Africa/Juba","CAT-2",tz_25,2},
{"Africa/Kampala","EAT-3",tz_26,1},
{"Africa/Khartoum","CAT-2",tz_27,1},
{"Africa/Kigali","CAT-2",tz_28,1},
{"Africa/Kinshasa","WAT-1",tz_29,1},
{"Africa/Lagos","WAT-1",tz_30,1},
{"Africa/Libreville","WAT-1",tz_31,1},
{"Africa/Lome","GMT0",tz_32,1},
{"Africa/Luanda","WAT-1",tz_33,1},
{"Africa/Lubumbashi","CAT-2",tz_34,1},
{"Africa/Lusaka","CAT-2",tz_35,1},
{"Africa/Malabo","WAT-1",tz_36,1},
{"Africa/Maputo","CAT-2",tz_37,1},
{"Africa/Maseru","SAST-2",tz_38,1},
{"Africa/Mbabane","SAST-2",tz_39,1},
{"Africa/Mogadishu","EAT-3",tz_40,1},
{"Africa/Monrovia","GMT0",tz_41,1},
{"Africa/Nairobi","EAT-3",tz_42,1},
{"Africa/Ndjamena","WAT-1",tz_43,1},
{"Africa/Niamey","WAT-1",tz_44,1},
{"Africa/Nouakchott","GMT0",tz_45,1},
{"Africa/Ouagadougou","GMT0",tz_46,1},
{"Africa/Porto-Novo","WAT-1",tz_47,1},
{"Africa/Sao_Tome","GMT0",tz_48,1},
{"Africa/Tripoli","EET-2",tz_49,1},
{"Africa/Tunis","CET-1",tz_50,1},
{"Africa/Windhoek","CAT-2",tz_51,1},
{"America/Anchorage","AKST9AKDT,M3.2.0,M11.1.0",tz_52,1},
{"America/Anguilla","AST4",tz_53,1},
{"America/Antigua","AST4",tz_54,1},
{"America/Araguaina","<-03>3",tz_55,1},
{"America/Argentina/Buenos_Aires","<-03>3",tz_56,1},
{"America/Argentina/Catamarca","<-03>3",tz_57,1},
{"America/Argentina/Cordoba","<-03>3",tz_58,1},
{"America/Argentina/Jujuy","<-03>3",tz_59,1},
{"America/Argentina/La_Rioja","<-03>3",tz_60,1},
{"America/Argentina/Mendoza","<-03>3",tz_61,1},
{"America/Argentina/Rio_Gallegos","<-03>3",tz_62,1},
{"America/Argentina/Salta","<-03>3",tz_63,1},
{"America/Argentina/San_Juan","<-03>3",tz_64,1},
{"America/Argentina/San_Luis","<-03>3",tz_65,1},
{"America/Argentina/Tucuman","<-03>3",tz_66,1},
{"America/Argentina/Ushuaia","<-03>3",tz_67,1},
{"America/Aruba","AST4",tz_68,1},
{"America/Asuncion","<-03>3",tz_69,12},
{"America/Atikokan","EST5",tz_70,1},
{"America/Bahia","<-03>3",tz_71,1},
{"America/Bahia_Banderas","CST6",tz_72,7},
{"America/Barbados","AST4",tz_73,1},
{"America/Belem","<-03>3",tz_74,1},
{"America/Belize","CST6",tz_75,1},
{"America/Blanc-Sablon","AST4",tz_76,1},
{"America/Boa_Vista","<-04>4",tz_77,1},
{"America/Bogota","<-05>5",tz_78,1},
{"America/Boise","MST7MDT,M3.2.0,M11.1.0",tz_79,1},
{"America/Cambridge_Bay","MST7MDT,M3.2.0,M11.1.0",tz_80,1},
{"America/Campo_Grande","<-04>4",tz_81,1},
{"America/Cancun","EST5",tz_82,1},
{"America/Caracas","<-04>4",tz_83,1},
{"America/Cayenne","<-03>3",tz_84,1},
{"America/Cayman","EST5",tz_85,1},
{"America/Chicago","CST6CDT,M3.2.0,M11.1.0",tz_86,1},
{"America/Chihuahua","CST6",tz_87,7},
{"America/Ciudad_Juarez","MST7MDT,M3.2.0,M11.1.0",tz_88,8},
{"America/Costa_Rica","CST6",tz_89,1},
{"America/Coyhaique","<-03>3",tz_90,12},
{"America/Creston","MST7",tz_91,1},
{"America/Cuiaba","<-04>4",tz_92,1},
{"America/Curacao","AST4",tz_93,1},
{"America/Dawson","MST7",tz_94,3},
{"America/Dawson_Creek","MST7",tz_95,1},
{"America/Denver","MST7MDT,M3.2.0,M11.1.0",tz_96,1},
{"America/Detroit","EST5EDT,M3.2.0,M11.1.0",tz_97,1},
{"America/Dominica","AST4",tz_98,1},
{"America/Edmonton","CST6",tz_99,15},
{"America/Eirunepe","<-05>5",tz_100,1},
{"America/El_Salvador","CST6",tz_101,1},
{"America/Fort_Nelson","MST7",tz_102,1},
{"America/Fortaleza","<-03>3",tz_103,1},
{"America/Glace_Bay","AST4ADT,M3.2.0,M11.1.0",tz_104,1},
{"America/Goose_Bay","AST4ADT,M3.2.0,M11.1.0",tz_105,1},
{"America/Grand_Turk","EST5EDT,M3.2.0,M11.1.0",tz_106,1},
{"America/Grenada","AST4",tz_107,1},
{"America/Guadeloupe","AST4",tz_108,1},
{"America/Guatemala","CST6",tz_109,1},
{"America/Guayaquil","<-05>5",tz_110,1},
{"America/Guyana","<-04>4",tz_111,1},
{"America/Halifax","AST4ADT,M3.2.0,M11.1.0",tz_112,1},
{"America/Havana","CST5CDT,M3.2.0/0,M11.1.0/1",tz_113,1},
{"America/Hermosillo","MST7",tz_114,1},
{"America/Indiana/Indianapolis","EST5EDT,M3.2.0,M11.1.0",tz_115,1},
{"America/Indiana/Knox","CST6CDT,M3.2.0,M11.1.0",tz_116,1},
{"America/Indiana/Marengo","EST5EDT,M3.2.0,M11.1.0",tz_117,1},
{"America/Indiana/Petersburg","EST5EDT,M3.2.0,M11.1.0",tz_118,1},
{"America/Indiana/Tell_City","CST6CDT,M3.2.0,M11.1.0",tz_119,1},
{"America/Indiana/Vevay","EST5EDT,M3.2.0,M11.1.0",tz_120,1},
{"America/Indiana/Vincennes","EST5EDT,M3.2.0,M11.1.0",tz_121,1},
{"America/Indiana/Winamac","EST5EDT,M3.2.0,M11.1.0",tz_122,1},
{"America/Inuvik","MST7MDT,M3.2.0,M11.1.0",tz_123,1},
{"America/Iqaluit","EST5EDT,M3.2.0,M11.1.0",tz_124,1},
{"America/Jamaica","EST5",tz_125,1},
{"America/Juneau","AKST9AKDT,M3.2.0,M11.1.0",tz_126,1},
{"America/Kentucky/Louisville","EST5EDT,M3.2.0,M11.1.0",tz_127,1},
{"America/Kentucky/Monticello","EST5EDT,M3.2.0,M11.1.0",tz_128,1},
{"America/Kralendijk","AST4",tz_129,1},
{"America/La_Paz","<-04>4",tz_130,1},
{"America/Lima","<-05>5",tz_131,1},
{"America/Los_Angeles","PST8PDT,M3.2.0,M11.1.0",tz_132,1},
{"America/Lower_Princes","AST4",tz_133,1},
{"America/Maceio","<-03>3",tz_134,1},
{"America/Managua","CST6",tz_135,1},
{"America/Manaus","<-04>4",tz_136,1},
{"America/Marigot","AST4",tz_137,1},
{"America/Martinique","AST4",tz_138,1},
{"America/Matamoros","CST6CDT,M3.2.0,M11.1.0",tz_139,1},
{"America/Mazatlan","MST7",tz_140,7},
{"America/Menominee","CST6CDT,M3.2.0,M11.1.0",tz_141,1},
{"America/Merida","CST6",tz_142,7},
{"America/Metlakatla","AKST9AKDT,M3.2.0,M11.1.0",tz_143,1},
{"America/Mexico_City","CST6",tz_144,7},
{"America/Miquelon","<-03>3<-02>,M3.2.0,M11.1.0",tz_145,1},
{"America/Moncton","AST4ADT,M3.2.0,M11.1.0",tz_146,1},
{"America/Monterrey","CST6",tz_147,7},
{"America/Montevideo","<-03>3",tz_148,1},
{"America/Montserrat","AST4",tz_149,1},
{"America/Nassau","EST5EDT,M3.2.0,M11.1.0",tz_150,1},
{"America/New_York","EST5EDT,M3.2.0,M11.1.0",tz_151,1},
{"America/Nome","AKST9AKDT,M3.2.0,M11.1.0",tz_152,1},
{"America/Noronha","<-02>2",tz_153,1},
{"America/North_Dakota/Beulah","CST6CDT,M3.2.0,M11.1.0",tz_154,1},
{"America/North_Dakota/Center","CST6CDT,M3.2.0,M11.1.0",tz_155,1},
{"America/North_Dakota/New_Salem","CST6CDT,M3.2.0,M11.1.0",tz_156,1},
{"America/Nuuk","<-02>2<-01>,M3.5.0/-1,M10.5.0/0",tz_157,9},
{"America/Ojinaga","CST6CDT,M3.2.0,M11.1.0",tz_158,8},
{"America/Panama","EST5",tz_159,1},
{"America/Paramaribo","<-03>3",tz_160,1},
{"America/Phoenix","MST7",tz_161,1},
{"America/Port-au-Prince","EST5EDT,M3.2.0,M11.1.0",tz_162,1},
{"America/Port_of_Spain","AST4",tz_163,1},
{"America/Porto_Velho","<-04>4",tz_164,1},
{"America/Puerto_Rico","AST4",tz_165,1},
{"America/Punta_Arenas","<-03>3",tz_166,1},
{"America/Rankin_Inlet","CST6CDT,M3.2.0,M11.1.0",tz_167,1},
{"America/Recife","<-03>3",tz_168,1},
{"America/Regina","CST6",tz_169,1},
{"America/Rio_Branco","<-05>5",tz_170,1},
{"America/Santarem","<-03>3",tz_171,1},
{"America/Santiago","<-04>4<-03>,M9.1.6/24,M4.1.6/24",tz_172,8},
{"America/Santo_Domingo","AST4",tz_173,1},
{"America/Sao_Paulo","<-03>3",tz_174,1},
{"America/Sitka","AKST9AKDT,M3.2.0,M11.1.0",tz_175,1},
{"America/St_Barthelemy","AST4",tz_176,1},
{"America/St_Johns","NST3:30NDT,M3.2.0,M11.1.0",tz_177,1},
{"America/St_Kitts","AST4",tz_178,1},
{"America/St_Lucia","AST4",tz_179,1},
{"America/St_Thomas","AST4",tz_180,1},
{"America/St_Vincent","AST4",tz_181,1},
{"America/Swift_Current","CST6",tz_182,1},
{"America/Tegucigalpa","CST6",tz_183,1},
{"America/Thule","AST4ADT,M3.2.0,M11.1.0",tz_184,1},
{"America/Tijuana","PST8PDT,M3.2.0,M11.1.0",tz_185,1},
{"America/Toronto","EST5EDT,M3.2.0,M11.1.0",tz_186,1},
{"America/Tortola","AST4",tz_187,1},
{"America/Vancouver","MST7",tz_188,15},
{"America/Whitehorse","MST7",tz_189,3},
{"America/Winnipeg","CST6CDT,M3.2.0,M11.1.0",tz_190,1},
{"America/Yakutat","AKST9AKDT,M3.2.0,M11.1.0",tz_191,1},
{"Arctic/Longyearbyen","CET-1CEST,M3.5.0,M10.5.0/3",tz_192,1},
{"Asia/Aden","<+03>-3",tz_193,1},
{"Asia/Almaty","<+05>-5",tz_194,2},
{"Asia/Amman","<+03>-3",tz_195,7},
{"Asia/Anadyr","<+12>-12",tz_196,1},
{"Asia/Aqtau","<+05>-5",tz_197,1},
{"Asia/Aqtobe","<+05>-5",tz_198,1},
{"Asia/Ashgabat","<+05>-5",tz_199,1},
{"Asia/Atyrau","<+05>-5",tz_200,1},
{"Asia/Baghdad","<+03>-3",tz_201,1},
{"Asia/Bahrain","<+03>-3",tz_202,1},
{"Asia/Baku","<+04>-4",tz_203,1},
{"Asia/Bangkok","<+07>-7",tz_204,1},
{"Asia/Barnaul","<+07>-7",tz_205,1},
{"Asia/Beirut","EET-2EEST,M3.5.0/0,M10.5.0/0",tz_206,1},
{"Asia/Bishkek","<+06>-6",tz_207,1},
{"Asia/Brunei","<+08>-8",tz_208,1},
{"Asia/Chita","<+09>-9",tz_209,1},
{"Asia/Colombo","<+0530>-5:30",tz_210,1},
{"Asia/Damascus","<+03>-3",tz_211,7},
{"Asia/Dhaka","<+06>-6",tz_212,1},
{"Asia/Dili","<+09>-9",tz_213,1},
{"Asia/Dubai","<+04>-4",tz_214,1},
{"Asia/Dushanbe","<+05>-5",tz_215,1},
{"Asia/Famagusta","EET-2EEST,M3.5.0/3,M10.5.0/4",tz_216,1},
{"Asia/Gaza","EET-2EEST,M3.4.4/50,M10.4.4/50",tz_217,195},
{"Asia/Hebron","EET-2EEST,M3.4.4/50,M10.4.4/50",tz_218,195},
{"Asia/Ho_Chi_Minh","<+07>-7",tz_219,1},
{"Asia/Hong_Kong","HKT-8",tz_220,1},
{"Asia/Hovd","<+07>-7",tz_221,1},
{"Asia/Irkutsk","<+08>-8",tz_222,1},
{"Asia/Jakarta","WIB-7",tz_223,1},
{"Asia/Jayapura","WIT-9",tz_224,1},
{"Asia/Jerusalem","IST-2IDT,M3.4.4/26,M10.5.0",tz_225,1},
{"Asia/Kabul","<+0430>-4:30",tz_226,1},
{"Asia/Kamchatka","<+12>-12",tz_227,1},
{"Asia/Karachi","PKT-5",tz_228,1},
{"Asia/Kathmandu","<+0545>-5:45",tz_229,1},
{"Asia/Kolkata","IST-5:30",tz_230,1},
{"Asia/Krasnoyarsk","<+07>-7",tz_231,1},
{"Asia/Kuala_Lumpur","<+08>-8",tz_232,1},
{"Asia/Kuching","<+08>-8",tz_233,1},
{"Asia/Kuwait","<+03>-3",tz_234,1},
{"Asia/Macau","CST-8",tz_235,1},
{"Asia/Magadan","<+11>-11",tz_236,1},
{"Asia/Makassar","WITA-8",tz_237,1},
{"Asia/Manila","PST-8",tz_238,1},
{"Asia/Muscat","<+04>-4",tz_239,1},
{"Asia/Nicosia","EET-2EEST,M3.5.0/3,M10.5.0/4",tz_240,1},
{"Asia/Novokuznetsk","<+07>-7",tz_241,1},
{"Asia/Novosibirsk","<+07>-7",tz_242,1},
{"Asia/Omsk","<+06>-6",tz_243,1},
{"Asia/Oral","<+05>-5",tz_244,1},
{"Asia/Phnom_Penh","<+07>-7",tz_245,1},
{"Asia/Pontianak","WIB-7",tz_246,1},
{"Asia/Pyongyang","KST-9",tz_247,1},
{"Asia/Qatar","<+03>-3",tz_248,1},
{"Asia/Qostanay","<+05>-5",tz_249,2},
{"Asia/Qyzylorda","<+05>-5",tz_250,1},
{"Asia/Riyadh","<+03>-3",tz_251,1},
{"Asia/Sakhalin","<+11>-11",tz_252,1},
{"Asia/Samarkand","<+05>-5",tz_253,1},
{"Asia/Seoul","KST-9",tz_254,1},
{"Asia/Shanghai","CST-8",tz_255,1},
{"Asia/Singapore","<+08>-8",tz_256,1},
{"Asia/Taipei","CST-8",tz_257,1},
{"Asia/Tashkent","<+05>-5",tz_258,1},
{"Asia/Tbilisi","<+04>-4",tz_259,1},
{"Asia/Tehran","<+0330>-3:30",tz_260,7},
{"Asia/Thimphu","<+06>-6",tz_261,1},
{"Asia/Tokyo","JST-9",tz_262,1},
{"Asia/Tomsk","<+07>-7",tz_263,1},
{"Asia/Ulaanbaatar","<+08>-8",tz_264,1},
{"Asia/Urumqi","<+06>-6",tz_265,1},
{"Asia/Vientiane","<+07>-7",tz_266,1},
{"Asia/Vladivostok","<+10>-10",tz_267,1},
{"Asia/Yakutsk","<+09>-9",tz_268,1},
{"Asia/Yangon","<+0630>-6:30",tz_269,1},
{"Asia/Yekaterinburg","<+05>-5",tz_270,1},
{"Asia/Yerevan","<+04>-4",tz_271,1},
{"Atlantic/Azores","<-01>1<+00>,M3.5.0/0,M10.5.0/1",tz_272,1},
{"Atlantic/Bermuda","AST4ADT,M3.2.0,M11.1.0",tz_273,1},
{"Atlantic/Canary","WET0WEST,M3.5.0/1,M10.5.0",tz_274,1},
{"Atlantic/Cape_Verde","<-01>1",tz_275,1},
{"Atlantic/Faroe","WET0WEST,M3.5.0/1,M10.5.0",tz_276,1},
{"Atlantic/Madeira","WET0WEST,M3.5.0/1,M10.5.0",tz_277,1},
{"Atlantic/Reykjavik","GMT0",tz_278,1},
{"Atlantic/South_Georgia","<-02>2",tz_279,1},
{"Atlantic/St_Helena","GMT0",tz_280,1},
{"Atlantic/Stanley","<-03>3",tz_281,1},
{"Australia/Adelaide","ACST-9:30ACDT,M10.1.0,M4.1.0/3",tz_282,1},
{"Australia/Brisbane","AEST-10",tz_283,1},
{"Australia/Broken_Hill","ACST-9:30ACDT,M10.1.0,M4.1.0/3",tz_284,1},
{"Australia/Darwin","ACST-9:30",tz_285,1},
{"Australia/Hobart","AEST-10AEDT,M10.1.0,M4.1.0/3",tz_286,1},
{"Australia/Melbourne","AEST-10AEDT,M10.1.0,M4.1.0/3",tz_287,1},
{"Australia/Perth","AWST-8",tz_288,1},
{"Australia/Sydney","AEST-10AEDT,M10.1.0,M4.1.0/3",tz_289,1},
{"Etc/UTC","UTC0",nullptr,0},
{"Europe/Amsterdam","CET-1CEST,M3.5.0,M10.5.0/3",tz_291,1},
{"Europe/Andorra","CET-1CEST,M3.5.0,M10.5.0/3",tz_292,1},
{"Europe/Astrakhan","<+04>-4",tz_293,1},
{"Europe/Athens","EET-2EEST,M3.5.0/3,M10.5.0/4",tz_294,1},
{"Europe/Belgrade","CET-1CEST,M3.5.0,M10.5.0/3",tz_295,1},
{"Europe/Berlin","CET-1CEST,M3.5.0,M10.5.0/3",tz_296,1},
{"Europe/Bratislava","CET-1CEST,M3.5.0,M10.5.0/3",tz_297,1},
{"Europe/Brussels","CET-1CEST,M3.5.0,M10.5.0/3",tz_298,1},
{"Europe/Bucharest","EET-2EEST,M3.5.0/3,M10.5.0/4",tz_299,1},
{"Europe/Budapest","CET-1CEST,M3.5.0,M10.5.0/3",tz_300,1},
{"Europe/Busingen","CET-1CEST,M3.5.0,M10.5.0/3",tz_301,1},
{"Europe/Chisinau","EET-2EEST,M3.5.0/3,M10.5.0/4",tz_302,6},
{"Europe/Copenhagen","CET-1CEST,M3.5.0,M10.5.0/3",tz_303,1},
{"Europe/Dublin","IST-1GMT0,M10.5.0,M3.5.0/1",tz_304,1},
{"Europe/Gibraltar","CET-1CEST,M3.5.0,M10.5.0/3",tz_305,1},
{"Europe/Guernsey","GMT0BST,M3.5.0/1,M10.5.0",tz_306,1},
{"Europe/Helsinki","EET-2EEST,M3.5.0/3,M10.5.0/4",tz_307,1},
{"Europe/Isle_of_Man","GMT0BST,M3.5.0/1,M10.5.0",tz_308,1},
{"Europe/Istanbul","<+03>-3",tz_309,1},
{"Europe/Jersey","GMT0BST,M3.5.0/1,M10.5.0",tz_310,1},
{"Europe/Kaliningrad","EET-2",tz_311,1},
{"Europe/Kirov","MSK-3",tz_312,1},
{"Europe/Kyiv","EET-2EEST,M3.5.0/3,M10.5.0/4",tz_313,1},
{"Europe/Lisbon","WET0WEST,M3.5.0/1,M10.5.0",tz_314,1},
{"Europe/Ljubljana","CET-1CEST,M3.5.0,M10.5.0/3",tz_315,1},
{"Europe/London","GMT0BST,M3.5.0/1,M10.5.0",tz_316,1},
{"Europe/Luxembourg","CET-1CEST,M3.5.0,M10.5.0/3",tz_317,1},
{"Europe/Madrid","CET-1CEST,M3.5.0,M10.5.0/3",tz_318,1},
{"Europe/Malta","CET-1CEST,M3.5.0,M10.5.0/3",tz_319,1},
{"Europe/Mariehamn","EET-2EEST,M3.5.0/3,M10.5.0/4",tz_320,1},
{"Europe/Minsk","<+03>-3",tz_321,1},
{"Europe/Monaco","CET-1CEST,M3.5.0,M10.5.0/3",tz_322,1},
{"Europe/Moscow","MSK-3",tz_323,1},
{"Europe/Oslo","CET-1CEST,M3.5.0,M10.5.0/3",tz_324,1},
{"Europe/Paris","CET-1CEST,M3.5.0,M10.5.0/3",tz_325,1},
{"Europe/Podgorica","CET-1CEST,M3.5.0,M10.5.0/3",tz_326,1},
{"Europe/Prague","CET-1CEST,M3.5.0,M10.5.0/3",tz_327,1},
{"Europe/Riga","EET-2EEST,M3.5.0/3,M10.5.0/4",tz_328,1},
{"Europe/Rome","CET-1CEST,M3.5.0,M10.5.0/3",tz_329,1},
{"Europe/Samara","<+04>-4",tz_330,1},
{"Europe/San_Marino","CET-1CEST,M3.5.0,M10.5.0/3",tz_331,1},
{"Europe/Sarajevo","CET-1CEST,M3.5.0,M10.5.0/3",tz_332,1},
{"Europe/Saratov","<+04>-4",tz_333,1},
{"Europe/Simferopol","MSK-3",tz_334,1},
{"Europe/Skopje","CET-1CEST,M3.5.0,M10.5.0/3",tz_335,1},
{"Europe/Sofia","EET-2EEST,M3.5.0/3,M10.5.0/4",tz_336,1},
{"Europe/Stockholm","CET-1CEST,M3.5.0,M10.5.0/3",tz_337,1},
{"Europe/Tallinn","EET-2EEST,M3.5.0/3,M10.5.0/4",tz_338,1},
{"Europe/Tirane","CET-1CEST,M3.5.0,M10.5.0/3",tz_339,1},
{"Europe/Ulyanovsk","<+04>-4",tz_340,1},
{"Europe/Vaduz","CET-1CEST,M3.5.0,M10.5.0/3",tz_341,1},
{"Europe/Vatican","CET-1CEST,M3.5.0,M10.5.0/3",tz_342,1},
{"Europe/Vienna","CET-1CEST,M3.5.0,M10.5.0/3",tz_343,1},
{"Europe/Vilnius","EET-2EEST,M3.5.0/3,M10.5.0/4",tz_344,1},
{"Europe/Volgograd","MSK-3",tz_345,2},
{"Europe/Warsaw","CET-1CEST,M3.5.0,M10.5.0/3",tz_346,1},
{"Europe/Zagreb","CET-1CEST,M3.5.0,M10.5.0/3",tz_347,1},
{"Europe/Zurich","CET-1CEST,M3.5.0,M10.5.0/3",tz_348,1},
{"Indian/Antananarivo","EAT-3",tz_349,1},
{"Indian/Chagos","<+06>-6",tz_350,1},
{"Indian/Christmas","<+07>-7",tz_351,1},
{"Indian/Cocos","<+0630>-6:30",tz_352,1},
{"Indian/Comoro","EAT-3",tz_353,1},
{"Indian/Kerguelen","<+05>-5",tz_354,1},
{"Indian/Mahe","<+04>-4",tz_355,1},
{"Indian/Maldives","<+05>-5",tz_356,1},
{"Indian/Mauritius","<+04>-4",tz_357,1},
{"Indian/Mayotte","EAT-3",tz_358,1},
{"Indian/Reunion","<+04>-4",tz_359,1},
{"Pacific/Apia","<+13>-13",tz_360,4},
{"Pacific/Auckland","NZST-12NZDT,M9.5.0,M4.1.0/3",tz_361,1},
{"Pacific/Bougainville","<+11>-11",tz_362,1},
{"Pacific/Chatham","<+1245>-12:45<+1345>,M9.5.0/2:45,M4.1.0/3:45",tz_363,1},
{"Pacific/Chuuk","<+10>-10",tz_364,1},
{"Pacific/Easter","<-06>6<-05>,M9.1.6/22,M4.1.6/22",tz_365,8},
{"Pacific/Efate","<+11>-11",tz_366,1},
{"Pacific/Fakaofo","<+13>-13",tz_367,1},
{"Pacific/Fiji","<+12>-12",tz_368,4},
{"Pacific/Funafuti","<+12>-12",tz_369,1},
{"Pacific/Galapagos","<-06>6",tz_370,1},
{"Pacific/Gambier","<-09>9",tz_371,1},
{"Pacific/Guadalcanal","<+11>-11",tz_372,1},
{"Pacific/Guam","ChST-10",tz_373,1},
{"Pacific/Honolulu","HST10",tz_374,1},
{"Pacific/Kiritimati","<+14>-14",tz_375,1},
{"Pacific/Kosrae","<+11>-11",tz_376,1},
{"Pacific/Kwajalein","<+12>-12",tz_377,1},
{"Pacific/Majuro","<+12>-12",tz_378,1},
{"Pacific/Marquesas","<-0930>9:30",tz_379,1},
{"Pacific/Nauru","<+12>-12",tz_380,1},
{"Pacific/Niue","<-11>11",tz_381,1},
{"Pacific/Norfolk","<+11>-11<+12>,M10.1.0,M4.1.0/3",tz_382,1},
{"Pacific/Noumea","<+11>-11",tz_383,1},
{"Pacific/Pago_Pago","SST11",tz_384,1},
{"Pacific/Palau","<+09>-9",tz_385,1},
{"Pacific/Pitcairn","<-08>8",tz_386,1},
{"Pacific/Pohnpei","<+11>-11",tz_387,1},
{"Pacific/Port_Moresby","<+10>-10",tz_388,1},
{"Pacific/Rarotonga","<-10>10",tz_389,1},
{"Pacific/Saipan","ChST-10",tz_390,1},
{"Pacific/Tahiti","<-10>10",tz_391,1},
{"Pacific/Tarawa","<+12>-12",tz_392,1},
{"Pacific/Tongatapu","<+13>-13",tz_393,1},
{"Pacific/Wallis","<+12>-12",tz_394,1},
};
}
