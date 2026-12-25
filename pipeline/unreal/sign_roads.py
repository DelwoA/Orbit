"""Road and town names in Sinhala and Tamil, and the bus routes of the area.

Only a handful of roads have a Sinhala name in OpenStreetMap. The others are written here word by word, so they are our reading of the
English name (class C). Tamil follows from the Sinhala by the usual change of letters, as on the boards of the road authority.
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from storefront_words import FAMILIES, GIVEN, LUCKY, PLACES

NAMES = {
    "abagahawatta": "අඹගහවත්ත", "aberathna": "අබේරත්න", "abhaya": "අභය", "ahalape": "අහලපේ", "aloka": "ආලෝක", "alubogahawatta": "අළුබෝගහවත්ත", "aluth": "අලුත්", "amarasinha": "අමරසිංහ",
    "ambagashandiya": "අඹගස්හන්දිය", "ambalangoda": "අම්බලන්ගොඩ", "anandarama": "ආනන්දාරාම", "anura": "අනුර", "aparekke": "අපරැක්කේ", "araliya": "අරලිය", "arewwala": "ඇරැව්වල", "erawwala": "ඇරැව්වල",
    "artigala": "ආටිගල", "atigala": "ආටිගල", "atagahawatta": "අටඹගහවත්ත", "athwela": "අත්වැල", "awasa": "ආවාස", "bandarawatte": "බණ්ඩාරවත්ත", "bankuwatta": "බංකුවත්ත", "battiyawatte": "බට්ටියවත්ත",
    "bimbarama": "බිම්බාරාම", "borupana": "බොරුපන", "buddhaloka": "බුද්ධාලෝක", "daham": "දහම්", "dampe": "දම්පේ", "dawatagahawatta": "දවටගහවත්ත", "delgahawatte": "දෙල්ගහවත්ත", "deniya": "දෙණිය", "deniyawatta": "දෙණියවත්ත",
    "denzil": "ඩෙන්සිල්", "devala": "දේවාල", "dewala": "දේවාල", "devananda": "දේවානන්ද", "dhammalankara": "ධම්මාලංකාර", "dharmarathna": "ධර්මරත්න", "diyagama": "දියගම", "duwawatte": "දූවවත්ත", "egodawatte": "එගොඩවත්ත",
    "ehalagahawatte": "ඇහැළගහවත්ත", "ekamuthu": "එකමුතු", "elhena": "ඇල්හේන", "elvitigala": "ඇල්විටිගල", "gajaba": "ගජබා", "galhenawatte": "ගල්හේනවත්ත", "galkanuwa": "ගල්කණුව", "galwaladeniya": "ගල්වලදෙණිය", "galwalalanda": "ගල්වලලන්ද",
    "gammanawatte": "ගම්මානවත්ත", "gampola": "ගම්පොල", "gamunu": "ගැමුණු", "gemunu": "ගැමුණු", "gamunupura": "ගැමුණුපුර", "gangabada": "ගංගාබඩ", "gangarama": "ගංගාරාම", "gangule": "ගඟුලේ", "gilbert": "ගිල්බට්",
    "gonamaditte": "ගෝනමඩිත්ත", "gorakapitiya": "ගොරකපිටිය", "gunaratna": "ගුණරත්න", "gunawardhana": "ගුණවර්ධන", "gurugama": "ගුරුගම", "honnantara": "හොන්නන්තර", "hadigama": "හැඩිගම", "halaththagoda": "හලත්තගොඩ",
    "halgaha": "හල්ගහ", "hamuda": "හමුදා", "hathalahagoda": "හතලහගොඩ", "henegedara": "හේනේගෙදර", "heraliyawala": "හෙරළියාවල", "hiripitiya": "හිරිපිටිය", "horathuduwa": "හොරතුඩුව", "ihala": "ඉහළ", "indibedda": "ඉඳිබැද්ද", "indibadda": "ඉඳිබැද්ද",
    "isuru": "ඉසුරු", "isurupura": "ඉසුරුපුර", "janasavi": "ජනසවි", "janatha": "ජනතා", "jaya": "ජය", "jayagath": "ජයගත්", "jayaliyagama": "ජයලියගම", "jayanthi": "ජයන්ති", "kaduwamulla": "කඩුවමුල්ල", "kahatagahawatta": "කහටගහවත්ත",
    "kahatuduwa": "කහතුඩුව", "kalugahawatta": "කලුගහවත්ත", "kalugahawatte": "කලුගහවත්ත", "kamathawatte": "කමතවත්ත", "kammal": "කම්මල්", "kammala": "කම්මල", "kanda": "කන්ද", "kandawala": "කන්දවල", "karadiyana": "කරදියාන", "kedella": "කැදැල්ල",
    "kindelpitiya": "කිඳෙල්පිටිය", "kirigampamunuwa": "කිරිගම්පමුණුව", "kirigampanuwa": "කිරිගම්පමුණුව", "kiriwattuduwa": "කිරිවත්තුඩුව", "kobbekaduwa": "කොබ්බෑකඩුව", "kosgashandiya": "කොස්ගස්හන්දිය", "koshena": "කොස්හේන", "koshinnawatte": "කොස්හින්නවත්ත",
    "koskanaththa": "කොස්කනත්ත", "kospalanwatta": "කොස්පලන්වත්ත", "kospelena": "කොස්පැලෑන", "koswatta": "කොස්වත්ත", "koswetiyana": "කොස්වැටියන", "kotagedara": "කොටගෙදර", "kothalawala": "කොතලාවල", "kudamaduwa": "කුඩාමාදූව", "kulasiri": "කුලසිරි",
    "kumarage": "කුමාරගේ", "kuruduwatta": "කුරුඳුවත්ත", "lankathilaka": "ලංකාතිලක", "madakissa": "මඩකිස්ස", "mahalwarawa": "මහල්වරාව", "makuluduwa": "මකුළුදූව", "makulugahawatte": "මකුළුගහවත්ත", "maligawa": "මාළිගාව", "mandavila": "මණ්ඩාවිල",
    "manike": "මැණිකේ", "mayura": "මයුර", "meda": "මැද", "medawala": "මැදවල", "medhananda": "මේධානන්ද", "meegahawatte": "මීගහවත්ත", "mihiri": "මිහිරි", "minuwanvila": "මිනුවන්විල", "mola": "මෝල", "molpe": "මෝල්පේ", "moranda": "මොරැන්ද",
    "murakutiya": "මුරකුටිය", "naagaha": "නාගහ", "nagahawaraya": "නාගහවරාය", "nahimi": "නාහිමි", "namal": "නාමල්", "neelammahara": "නීලම්මහර", "nidahas": "නිදහස්", "nirmana": "නිර්මාණ", "nisala": "නිසල", "nisansala": "නිසංසලා", "niwasa": "නිවාස",
    "niyandagala": "නියඳගල", "pahala": "පහළ", "palagama": "පලාගම", "papiliwala": "පැපිලිවල", "papliwala": "පැපිලිවල", "pasal": "පාසල්", "pasan": "පසන්", "pethum": "පැතුම්", "pinidiyagarawatta": "පිනිදියාගාරවත්ත", "podujana": "පොදුජන",
    "pokuna": "පොකුණ", "polkotuwa": "පොල්කොටුව", "polwatta": "පොල්වත්ත", "prabuddha": "ප්‍රබුද්ධ", "pragathi": "ප්‍රගති", "premarathna": "ප්‍රේමරත්න", "premarthna": "ප්‍රේමරත්න", "priya": "ප්‍රිය", "rahula": "රාහුල", "ramya": "රම්‍ය",
    "ranpokuna": "රන්පොකුණ", "rathmal": "රත්මල්", "rathna": "රත්න", "ravana": "රාවණා", "rubberwatte": "රබර්වත්ත", "ruvan": "රුවන්", "salgahawatte": "සල්ගහවත්ත", "salgas": "සල්ගස්", "salmal": "සල්මල්", "samanpura": "සමන්පුර", "sambodhi": "සම්බෝධි",
    "sambuddhiwatta": "සම්බුද්ධිවත්ත", "sampath": "සම්පත්", "samupakara": "සමූපකාර", "sandunpura": "සඳුන්පුර", "sarana": "සරණ", "saranankara": "සරණංකර", "saranapala": "සරණපාල", "saranathissa": "සරණතිස්ස", "sarvodaya": "සර්වෝදය", "seewali": "සීවලී",
    "senasuma": "සැනසුම", "sepallee": "සේපාලි", "sevana": "සෙවණ", "sewa": "සේවා", "shantha": "ශාන්ත", "shasanawardana": "ශාසනවර්ධන", "shramadana": "ශ්‍රමදාන", "siribara": "සිරිබර", "sirimangala": "සිරිමංගල", "siripa": "සිරිපා", "sobana": "සෝභන",
    "sobitha": "සෝභිත", "somalankara": "සෝමාලංකාර", "somarathana": "සෝමරතන", "sri": "ශ්‍රී", "subasadaka": "සුභසාධක", "subodha": "සුබෝධ", "sucharitha": "සුචරිත", "sudarshana": "සුදර්ශන", "sumaga": "සුමග", "sumeda": "සුමේධ", "sumudu": "සුමුදු",
    "sundara": "සුන්දර", "susiri": "සුසිරි", "swashakthi": "ස්වශක්ති", "thalagala": "තලගල", "thambiliwatta": "තැඹිලිවත්ත", "thapodha": "තපෝධ", "thappawatte": "තප්පවත්ත", "thelawala": "තෙලවල", "thilina": "තිළිණ", "thissa": "තිස්ස", "tissa": "තිස්ස",
    "thotupola": "තොටුපොළ", "udawatta": "උඩවත්ත", "undurugoda": "උඳුරුගොඩ", "vidyala": "විද්‍යාල", "vihara": "විහාර", "vijaya": "විජය", "vishwakalawa": "විශ්වකලාව", "wishawakalawa": "විශ්වකලාව", "viwekarama": "විවේකාරාම", "wanigasuriya": "වනිගසූරිය",
    "waniyara": "වනියාර", "wata": "වට", "watta": "වත්ත", "weda": "වෙද", "wedamawatha": "වෙදමාවත", "weediyagoda": "වීදියගොඩ", "weera": "වීර", "weerodhara": "වීරෝදාර", "welakumbura": "වෙලකුඹුර", "weli": "වැලි", "weliwita": "වැලිවිට", "welpahala": "වෙල්පහල",
    "weragoda": "වේරගොඩ", "wickramage": "වික්‍රමගේ", "wijayapura": "විජයපුර", "wijithapura": "විජිතපුර", "wimal": "විමල්", "yatiyanawatta": "යටියනවත්ත", "yodha": "යෝධ", "yogasrama": "යෝගාශ්‍රම", "salgado": "සැල්ගාදෝ",
    "john": "ජෝන්", "vimala": "විමල", "lotus": "ලෝටස්", "green": "ග්‍රීන්", "blue": "බ්ලූ", "drive": "ඩ්‍රයිව්", "valley": "වැලි", "park": "පාක්", "link": "ලින්ක්",
    "first": "පළමු", "1st": "පළමු", "second": "දෙවන", "2nd": "දෙවන", "third": "තෙවන", "3rd": "තෙවන", "fourth": "සිව්වන", "4th": "සිව්වන", "fifth": "පස්වන", "street": "වීදිය", "cross": "හරස්", "garden": "උයන", "gardens": "උයන",
    "terrace": "පෙදෙස", "estate": "වතුයාය", "watte": "වත්ත", "north": "උතුරු", "south": "දකුණු", "east": "නැගෙනහිර", "west": "බටහිර", "circular": "වටරවුම්",
    "new": "නව", "old": "පරණ", "school": "පාසල්", "temple": "පන්සල්", "church": "පල්ලියේ", "cemetery": "කනත්ත", "lake": "වැව්", "station": "ස්ථාන", "hospital": "රෝහල්", "university": "විශ්වවිද්‍යාල", "mill": "මෝල්", "army": "හමුදා", "camp": "කඳවුරු",
    "ferry": "තොටුපළ", "play": "ක්‍රීඩා", "ground": "පිටිය", "bypass": "අතුරු", "housing": "නිවාස", "scheme": "යෝජනා ක්‍රමය", "airport": "ගුවන්තොටුපළ", "kovil": "කෝවිල්", "galle": "ගාලු", "main": "ප්‍රධාන", "bank": "බැංකු",
    "road": "පාර", "rd": "පාර", "mawatha": "මාවත", "mwatte": "මාවත", "lane": "පටුමග", "place": "පෙදෙස", "pedesa": "පෙදෙස", "avenue": "මාවත", "uyana": "උයන", "udyana": "උද්‍යාන", "patumaga": "පටුමග",
}
for group in (FAMILIES, GIVEN, LUCKY):
    for en, si, _ in group:
        NAMES.setdefault(en.lower(), si)
for en, (si, _) in PLACES.items():
    NAMES[en.lower()] = si
ROUTES = [("120", "Colombo", "Horana"), ("120", "Colombo", "Kesbewa"), ("255", "Kottawa", "Mount Lavinia"), ("162", "Colombo", "Bandaragama"), ("158", "Moratuwa", "Piliyandala"), ("342", "Kottawa", "Piliyandala"),
          ("296", "Kottawa", "Piliyandala"), ("341", "Maharagama", "Piliyandala"), ("149", "Bandaragama", "Piliyandala"), ("157", "Kahapola", "Piliyandala"), ("159", "Palagama", "Piliyandala"), ("295", "Dampe", "Piliyandala"),
          ("127", "Moragahahena", "Piliyandala"), ("139", "Kahathuduwa", "Kalubowila"), ("280", "Horana", "Maharagama")]
MORE_PLACES = {"Mount Lavinia": ("ගල්කිස්ස", "கல்கிசை"), "Kahapola": ("කහපොල", "கஹபொல"), "Palagama": ("පලාගම", "பலாகம"), "Dampe": ("දම්පේ", "தம்பே"), "Moragahahena": ("මොරගහහේන", "மொரகஹஹேன"), "Kalubowila": ("කලුබෝවිල", "களுபோவில")}

# Sinhala letters and the Tamil ones that are written for them.
CONSONANTS = {"ක": "க", "ඛ": "க", "ග": "க", "ඝ": "க", "ඞ": "ங", "ඟ": "ங்க", "ච": "ச", "ඡ": "ச", "ජ": "ஜ", "ඣ": "ஜ", "ඤ": "ஞ", "ඥ": "ஞ", "ට": "ட", "ඨ": "ட", "ඩ": "ட", "ඪ": "ட", "ණ": "ண", "ඬ": "ண்ட", "ත": "த", "ථ": "த", "ද": "த", "ධ": "த",
              "න": "ன", "ඳ": "ந்த", "ප": "ப", "ඵ": "ப", "බ": "ப", "භ": "ப", "ම": "ம", "ඹ": "ம்ப", "ය": "ய", "ර": "ர", "ල": "ல", "ව": "வ", "ශ": "ஷ", "ෂ": "ஷ", "ස": "ச", "හ": "ஹ", "ළ": "ள", "ෆ": "ப"}
SIGNS = {"ා": "ா", "ැ": "ெ", "ෑ": "ே", "ි": "ி", "ී": "ீ", "ු": "ு", "ූ": "ூ", "ෙ": "ெ", "ේ": "ே", "ෛ": "ை", "ො": "ொ", "ෝ": "ோ", "ෞ": "ௌ", "්": "்", "ෘ": "்ரு"}
VOWELS = {"අ": "அ", "ආ": "ஆ", "ඇ": "எ", "ඈ": "ஏ", "ඉ": "இ", "ඊ": "ஈ", "උ": "உ", "ඌ": "ஊ", "එ": "எ", "ඒ": "ஏ", "ඔ": "ஒ", "ඕ": "ஓ"}
ENDS = {si: ta for si, ta in PLACES.values()} | {
    "පළමු": "முதலாம்", "දෙවන": "இரண்டாம்", "තෙවන": "மூன்றாம்", "සිව්වන": "நான்காம்", "පස්වන": "ஐந்தாம்", "පල්ලියේ": "தேவாலய", "පාසල්": "பாடசாலை", "පන්සල්": "விகாரை", "රෝහල්": "வைத்தியசாலை",
    "පිටිය": "மைதான", "වැව්": "குள", "නව": "புதிய", "පරණ": "பழைய", "වීදිය": "தெரு", "පාර": "வீதி", "මාවත": "மாவத்தை", "පටුමග": "ஒழுங்கை", "පෙදෙස": "பிளேஸ்", "උයන": "உயன"}


def to_tamil(sinhala):
    out = []
    for word in sinhala.split(" "):
        if word in ENDS:
            out.append(ENDS[word])
            continue
        word, line = word.replace("ශ්‍රී", "\x01").replace("\u200d", ""), ""
        for i, c in enumerate(word):
            if c == "\x01":
                line += "ஸ்ரீ"
            elif c == "ං":
                line += "ங்" if word[i + 1:i + 2] in ("ක", "ග") else "ம்"
            elif c == "න":
                line += "ந" if i == 0 or word[i + 1:i + 3] in ("්ත", "්ද", "්ධ") else "ன"
            elif c == "ස" and word[i + 1:i + 2] == "්":
                line += "ஸ"
            else:
                line += CONSONANTS.get(c) or SIGNS.get(c) or VOWELS.get(c) or c
        out.append(line)
    return " ".join(out)


def road_name(name):
    """(English, Sinhala, Tamil) of a road; Sinhala and Tamil are empty when a word of the name is not known."""
    english = re.sub(r"\s*,.*", "", name).strip()
    english = re.sub(r"[\u0d80-\u0dff\u200d]+.*", "", english).strip()
    english = " ".join(w if w.isupper() or "." in w else w[:1].upper() + w[1:] for w in english.split())
    english = re.sub(r"\bRD\b|\bRd\b", "Road", english)
    out = []
    for part in re.split(r"(\s*-\s*|\s+)", english):
        if not part.strip():
            out.append(" ")
        elif part.strip() == "-":
            out.append(" - ")
        elif re.fullmatch(r"\d+(st|nd|rd|th)", part, re.I):
            out.append(re.match(r"\d+", part)[0] + " වන")
        elif part.lower().strip(".") in NAMES:
            out.append(NAMES[part.lower().strip(".")])
        else:
            return english, "", ""
    sinhala = re.sub(r"\s+", " ", "".join(out)).strip()
    return english, sinhala, to_tamil(sinhala).replace("வன", "ஆவது")
