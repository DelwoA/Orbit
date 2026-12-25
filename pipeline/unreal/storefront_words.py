"""Words for the shopfronts, each in English, Sinhala and Tamil: names, places, trades and what boards say.

Spelling: Sinhala needs a zero width joiner (U+200D) in joined letters such as those of "ශ්‍රී"; the test looks for joins
that lost it. All shop names made from these lists are invented; storefronts.py leaves out any that a real business has.
"""

# Family names that are common south of Colombo.
FAMILIES = [
    ("Perera", "පෙරේරා", "பெரேரா"), ("Silva", "සිල්වා", "சில்வா"), ("Fernando", "ප්‍රනාන්දු", "பெர்னாண்டோ"), ("De Silva", "ද සිල්වා", "டி சில்வா"),
    ("Peiris", "පීරිස්", "பீரிஸ்"), ("Jayasinghe", "ජයසිංහ", "ஜயசிங்க"), ("Wijesinghe", "විජේසිංහ", "விஜேசிங்க"), ("Gunawardana", "ගුණවර්ධන", "குணவர்தன"),
    ("Ranasinghe", "රණසිංහ", "ரணசிங்க"), ("Bandara", "බණ්ඩාර", "பண்டார"), ("Karunaratne", "කරුණාරත්න", "கருணாரத்ன"), ("Dissanayake", "දිසානායක", "திசாநாயக்க"),
    ("Amarasinghe", "අමරසිංහ", "அமரசிங்க"), ("Jayawardena", "ජයවර්ධන", "ஜயவர்தன"), ("Senevirathne", "සෙනෙවිරත්න", "செனவிரத்ன"), ("Gunasekara", "ගුණසේකර", "குணசேகர"),
    ("Hettiarachchi", "හෙට්ටිආරච්චි", "ஹெட்டிஆராச்சி"), ("Weerasinghe", "වීරසිංහ", "வீரசிங்க"), ("Liyanage", "ලියනගේ", "லியனகே"), ("Gamage", "ගමගේ", "கமகே"),
    ("Edirisinghe", "එදිරිසිංහ", "எதிரிசிங்க"), ("Munasinghe", "මුණසිංහ", "முனசிங்க"), ("Abeysinghe", "අබේසිංහ", "அபேசிங்க"), ("Rathnayake", "රත්නායක", "ரத்நாயக்க"),
    ("Pathirana", "පතිරණ", "பத்திரன"), ("Jayakody", "ජයකොඩි", "ஜயகொடி"), ("Samarasinghe", "සමරසිංහ", "சமரசிங்க"), ("Wickramasinghe", "වික්‍රමසිංහ", "விக்ரமசிங்க"),
    ("Cooray", "කුරේ", "குரே"), ("Rodrigo", "රොඩ්‍රිගෝ", "ரொட்ரிகோ"), ("Mendis", "මෙන්ඩිස්", "மெண்டிஸ்"), ("Gomes", "ගෝමස්", "கோமஸ்"), ("Dias", "ඩයස්", "டயஸ்"),
    ("Alwis", "අල්විස්", "அல்விஸ்"), ("Kumarasiri", "කුමාරසිරි", "குமாரசிறி"), ("Sumanadasa", "සුමනදාස", "சுமணதாச"), ("Piyadasa", "පියදාස", "பியதாச"),
    ("Somapala", "සෝමපාල", "சோமபால"), ("Gunapala", "ගුණපාල", "குணபால"), ("Ariyadasa", "අරියදාස", "ஆரியதாச"), ("Kodikara", "කොඩිකාර", "கொடிகார"), ("Welikala", "වැලිකල", "வெலிகல"),
]
# Given names: owners and, very often, their children.
GIVEN = [
    ("Nimal", "නිමල්", "நிமல்"), ("Sunil", "සුනිල්", "சுனில்"), ("Kamal", "කමල්", "கமல்"), ("Chamara", "චාමර", "சாமர"), ("Nuwan", "නුවන්", "நுவன்"),
    ("Ruwan", "රුවන්", "ருவன்"), ("Asanka", "අසංක", "அசங்க"), ("Chaminda", "චමින්ද", "சமிந்த"), ("Dilshan", "ඩිල්ෂාන්", "டில்ஷான்"), ("Tharindu", "තරිඳු", "தரிந்து"),
    ("Kasun", "කසුන්", "கசுன்"), ("Lahiru", "ලහිරු", "லஹிரு"), ("Isuru", "ඉසුරු", "இசுரு"), ("Sandun", "සඳුන්", "சந்துன்"), ("Saman", "සමන්", "சமன்"),
    ("Upul", "උපුල්", "உபுல்"), ("Ajith", "අජිත්", "அஜித்"), ("Ranjith", "රංජිත්", "ரஞ்சித்"), ("Gayan", "ගයාන්", "கயான்"), ("Nilmini", "නිල්මිණි", "நில்மினி"),
    ("Dilani", "දිලානි", "திலானி"), ("Chandani", "චාන්දනී", "சாந்தனி"), ("Malkanthi", "මල්කාන්ති", "மல்காந்தி"), ("Anoma", "අනෝමා", "அனோமா"), ("Rupika", "රූපිකා", "ரூபிகா"),
    ("Nadeesha", "නදීෂා", "நதீஷா"), ("Thilini", "තිළිණි", "திலினி"), ("Hiruni", "හිරුණි", "ஹிருணி"), ("Ishara", "ඉෂාරා", "இஷாரா"), ("Dulani", "දුලානි", "துலானி"),
    ("Sithum", "සිතුම්", "சிதும்"), ("Nethmi", "නෙත්මි", "நெத்மி"), ("Sasindu", "සසිඳු", "சசிந்து"), ("Dinuja", "දිනුජ", "தினுஜ"), ("Senuli", "සෙනුලි", "செனுலி"),
    ("Oshadi", "ඕෂධී", "ஓஷதி"), ("Kavindu", "කවිඳු", "கவிந்து"), ("Sanduni", "සඳුනි", "சந்துனி"), ("Vihanga", "විහඟ", "விஹங்க"), ("Yasiru", "යසිරු", "யசிரு"),
    ("Pasindu", "පසිඳු", "பசிந்து"), ("Methmi", "මෙත්මි", "மெத்மி"), ("Ravindu", "රවිඳු", "ரவிந்து"), ("Sahan", "සහන්", "சஹன்"), ("Dilmi", "දිල්මි", "தில்மி"), ("Janaka", "ජනක", "ஜனக"),
]
# Lucky, religious and pretty words.
LUCKY = [
    ("Siri", "සිරි", "சிறி"), ("Jayasiri", "ජයසිරි", "ஜயசிறி"), ("Sandaru", "සඳරු", "சந்தரு"), ("Samudra", "සමුද්‍රා", "சமுத்திரா"), ("Mangala", "මංගල", "மங்கள"),
    ("Subha", "සුභ", "சுப"), ("Dimuthu", "දිමුතු", "திமுது"), ("Tharuka", "තාරුකා", "தாருகா"), ("Swarna", "ස්වර්ණ", "சுவர்ண"), ("Ranmal", "රන්මල්", "ரன்மல்"),
    ("Rividu", "රිවිදු", "ரிவிது"), ("Diriya", "දිරිය", "திரிய"), ("Shakthi", "ශක්ති", "சக்தி"), ("Samagi", "සමගි", "சமகி"), ("Sathuta", "සතුට", "சதுட"),
    ("Suwasetha", "සුවසෙත", "சுவசெத"), ("Ruwanara", "රුවනර", "ருவனர"), ("Pubudu", "පුබුදු", "புபுது"), ("Sisila", "සිසිල", "சிசில"), ("Wasana", "වාසනා", "வாசனா"),
    ("Nelum", "නෙළුම්", "நெலும்"), ("Araliya", "අරලිය", "அரலிய"), ("Olu", "ඕලු", "ஓலு"), ("Manel", "මානෙල්", "மானெல்"), ("Kusum", "කුසුම්", "குசும்"),
    ("Gamini", "ගාමිණී", "காமினி"), ("Dharshana", "දර්ශන", "தர்ஷன"), ("Senasa", "සෙනස", "செனச"), ("Asiri", "ආසිරි", "ஆசிரி"), ("Nawa Jeewa", "නව ජීව", "நவ ஜீவ"),
    ("Lakmina", "ලක්මිණ", "லக்மின"), ("Sri Vijaya", "ශ්‍රී විජය", "ஸ்ரீ விஜய"), ("Sri Lakshmi", "ශ්‍රී ලක්ෂ්මී", "ஸ்ரீ லக்ஷ்மி"), ("Deepthi", "දීප්ති", "தீப்தி"),
    ("Udaya", "උදය", "உதய"), ("Ransara", "රන්සර", "ரன்சர"), ("Mihira", "මිහිර", "மிஹிர"), ("Singha", "සිංහ", "சிங்க"), ("Thilaka", "තිලක", "திலக"), ("Vishwa", "විශ්ව", "விஷ்வ"),
]
# English words that shopkeepers like; written in Sinhala letters by sound.
MODERN = [
    ("New City", "නිව් සිටි", "நியூ சிட்டி"), ("Royal", "රෝයල්", "றோயல்"), ("Star", "ස්ටාර්", "ஸ்டார்"), ("Lucky", "ලකී", "லக்கி"), ("Golden", "ගෝල්ඩන්", "கோல்டன்"),
    ("Smart", "ස්මාර්ට්", "ஸ்மார்ட்"), ("Family", "ෆැමිලි", "பெமிலி"), ("Metro", "මෙට්‍රෝ", "மெட்ரோ"), ("Green", "ග්‍රීන්", "கிரீன்"), ("Sunrise", "සන්රයිස්", "சன்ரைஸ்"),
    ("Ceylon", "සිලෝන්", "சிலோன்"), ("Prime", "ප්‍රයිම්", "பிரைம்"), ("Lake Side", "ලේක් සයිඩ්", "லேக் சைட்"), ("Classic", "ක්ලැසික්", "கிளாசிக்"), ("Pearl", "පර්ල්", "பேர்ல்"),
    ("Best", "බෙස්ට්", "பெஸ்ட்"), ("City", "සිටි", "சிட்டி"), ("Diamond", "ඩයමන්ඩ්", "டயமண்ட்"), ("Elite", "එලීට්", "எலைட்"), ("Lanka", "ලංකා", "லங்கா"),
]
PLACES = {
    "Piliyandala": ("පිළියන්දල", "பிலியந்தலை"), "Kesbewa": ("කැස්බෑව", "கெஸ்பேவ"), "Polgasowita": ("පොල්ගස්ඕවිට", "பொல்கஸ்ஓவிட்ட"), "Mavittara": ("මාවිත්තර", "மாவித்தர"),
    "Bokundara": ("බොකුන්දර", "பொகுந்தர"), "Suwarapola": ("සුවාරපොල", "சுவாரபொல"), "Batakettara": ("බටකෙත්තර", "பட்டகெத்தர"), "Madapatha": ("මඩපාත", "மடபாத"),
    "Makandana": ("මාකන්දන", "மாகந்தன"), "Halpita": ("හල්පිට", "ஹல்பிட்ட"), "Honnanthara": ("හොන්නන්තර", "ஹொன்னந்தர"), "Siddamulla": ("සිද්ධමුල්ල", "சித்தமுல்ல"),
    "Mattegoda": ("මත්තේගොඩ", "மத்தேகொட"), "Wethara": ("වෑතර", "வேத்தர"), "Jamburaliya": ("ජම්බුරලිය", "ஜம்புரலிய"), "Miriswatta": ("මිරිස්වත්ත", "மிரிஸ்வத்த"),
    "Kahathuduwa": ("කහතුඩුව", "கஹதுடுவ"), "Werahera": ("වෙරහැර", "வெரஹெர"), "Boralesgamuwa": ("බොරලැස්ගමුව", "பொரலஸ்கமுவ"), "Moratuwa": ("මොරටුව", "மொறட்டுவை"),
    "Maharagama": ("මහරගම", "மஹரகம"), "Kottawa": ("කොට්ටාව", "கொட்டாவ"), "Colombo": ("කොළඹ", "கொழும்பு"), "Horana": ("හොරණ", "ஹொரணை"),
    "Bandaragama": ("බණ්ඩාරගම", "பண்டாரகம"), "Ratmalana": ("රත්මලාන", "இரத்மலானை"), "Dehiwala": ("දෙහිවල", "தெஹிவளை"), "Nampamunuwa": ("නාම්පමුණුව", "நாம்பமுனுவ"),
    "Homagama": ("හෝමාගම", "ஹோமாகம"), "Katubedda": ("කටුබැද්ද", "கட்டுபெத்த"), "Bolgoda": ("බොල්ගොඩ", "பொல்கொட"), "Mampe": ("මාම්පේ", "மாம்பே"),
    "Thumbowila": ("තුඹෝවිල", "தும்போவில"), "Kolamunna": ("කොළමුන්න", "கொலமுன்ன"), "Pettah": ("පිටකොටුව", "புறக்கோட்டை"),
}


class Trade:
    """What a shop sells. `after` are words that follow a name, `line` says the trade alone; both as (English, Sinhala, Tamil)."""

    def __init__(self, room, town, lane, after, line, services, si_services, goods, hues, hours, front, icon):
        self.room, self.town, self.lane, self.after, self.line = room, town, lane, after, line      # town and lane: how common it is there
        self.services, self.si_services, self.goods, self.hues, self.hours, self.front, self.icon = services, si_services, goods, hues, hours, front, icon


STORES, CENTRE = ("Stores", "ස්ටෝර්ස්", "ஸ்டோர்ஸ்"), ("Centre", "සෙන්ටර්", "சென்டர்")
RED, YELLOW, BLUE, GREEN, ORANGE, PINK, PURPLE, BLACK, WHITE, BROWN, TEAL = range(11)

TRADES = {
    "grocery": Trade("grocery", 7, 26, [STORES, ("Grocery", "ග්‍රොසරි", "குரோசரி"), ("Super", "සුපර්", "சுப்பர்"), ("Trade Centre", "ට්‍රේඩ් සෙන්ටර්", "டிரேட் சென்டர்")],
                     [("Grocery & Household Goods", "සිල්ලර බඩු වෙළඳසැල", "மளிகைக் கடை"), ("Rice, Coconut & Groceries", "සහල්, පොල්, සිල්ලර බඩු", "அரிசி, தேங்காய், மளிகை")],
                     ["Rice", "Dhal", "Sugar", "Milk Powder", "Spices", "Coconut", "Eggs", "Soap"], ["සහල්", "පරිප්පු", "සීනි", "කිරිපිටි", "තුනපහ", "පොල්", "බිත්තර"],
                     ["long_life_food", "yellow_onion", "all_purpose_cleaner"], [RED, YELLOW, GREEN, BLUE], (6.5, 21.5), "open", "basket"),
    "supermarket": Trade("supermarket", 1, 0.3, [("Super City", "සුපර් සිටි", "சுப்பர் சிட்டி"), ("Mini Market", "මිනි මාර්කට්", "மினி மார்க்கெட்")],
                         [("Supermarket", "සුපිරි වෙළඳසැල", "சுப்பர் மார்க்கெட்")], ["Groceries", "Fresh Vegetables", "Frozen Food", "Household"], ["එළවළු", "සිල්ලර බඩු", "මස් මාළු"],
                         ["bananas", "food_apple_01", "long_life_food"], [GREEN, RED, ORANGE], (8, 21.5), "glass", "basket"),
    "pharmacy": Trade("pharmacy", 7, 2.5, [("Pharmacy", "ෆාමසිය", "மருந்தகம்"), ("Medicals", "මෙඩිකල්ස්", "மெடிக்கல்ஸ்")], [("Pharmacy", "ෆාමසිය", "மருந்தகம்")],
                      ["Medicine", "Baby Items", "Cosmetics", "Surgical Items", "Blood Pressure"], ["ඖෂධ", "ළදරු භාණ්ඩ", "විලවුන්", "රුධිර පීඩනය මැනීම"],
                      ["medical_box"], [GREEN, BLUE, WHITE], (8, 22), "glass", "cross"),
    "clinic": Trade("office", 3, 1, [("Medical Centre", "මෙඩිකල් සෙන්ටර්", "மெடிக்கல் சென்டர்"), ("Dental Surgery", "දන්ත සායනය", "பல் மருத்துவ நிலையம்")],
                    [("Medical Centre", "වෛද්‍ය මධ්‍යස්ථානය", "மருத்துவ நிலையம்")], ["Doctor Channelling", "Laboratory", "ECG", "Dental"], ["වෛද්‍ය පරීක්ෂණ", "රසායනාගාර සේවා"],
                    ["medical_box"], [BLUE, TEAL, WHITE, GREEN], (7, 21), "glass", "cross"),
    "ayurveda": Trade("pharmacy", 1.5, 2, [("Ayurveda", "ආයුර්වේද", "ஆயுர்வேத"), ("Herbal", "හර්බල්", "ஹேர்பல்")], [("Ayurvedic Medicine", "ආයුර්වේද බෙහෙත්", "ஆயுர்வேத மருந்து")],
                      ["Herbal Oil", "Kasaya", "Balm"], ["බෙහෙත් තෙල්", "කසාය", "අරිෂ්ට"], ["brass_pot_01"], [GREEN, BROWN, YELLOW], (8, 19), "open", "leaf"),
    "optician": Trade("pharmacy", 2, 0.2, [("Opticians", "ඔප්ටීෂන්ස්", "ஒப்டிஷியன்ஸ்"), ("Vision Care", "විෂන් කෙයාර්", "விஷன் கெயார்")], [("Spectacles & Eye Tests", "ඇස් කණ්ණාඩි", "மூக்குக்கண்ணாடி")],
                      ["Eye Testing", "Contact Lenses", "Sunglasses"], ["ඇස් පරීක්ෂාව", "කණ්ණාඩි රාමු"], [], [BLUE, WHITE, BLACK], (9, 19), "glass", "glasses"),
    "textiles": Trade("textiles", 8, 2, [("Textiles", "ටෙක්ස්ටයිල්ස්", "டெக்ஸ்டைல்ஸ்"), ("Fashion", "ෆැෂන්", "பேஷன்"), ("Fashion House", "ෆැෂන් හවුස්", "பேஷன் ஹவுஸ்")],
                      [("Ladies, Gents & Kids Wear", "රෙදිපිළි හා ඇඳුම්", "ஆடைகள்")], ["Sarees", "School Uniforms", "Kids Wear", "Curtains"], ["සාරි", "පාසල් නිල ඇඳුම්", "ළමා ඇඳුම්"],
                      [], [PINK, RED, PURPLE, BLACK], (9, 20), "glass", "shirt"),
    "tailor": Trade("textiles", 2.5, 3.5, [("Tailors", "ටේලර්ස්", "டெய்லர்ஸ்"), ("Tailor Shop", "ටේලර් ෂොප්", "டெய்லர் ஷொப்")], [("Tailoring", "ඇඳුම් මැසීම", "தையல்")],
                    ["Shirts", "Trousers", "Saree Blouses", "Alterations"], ["කමිස", "කලිසම්", "සාරි හැට්ට"], [], [BLUE, RED, BROWN], (8.5, 19), "open", "scissors"),
    "shoes": Trade("shoes", 3, 0.5, [("Shoe Palace", "ෂූ පැලස්", "ஷூ பெலஸ்"), ("Footwear", "ෆුට්වෙයාර්", "புட்வெயார்")], [("Shoes & Bags", "පාවහන් හා බෑග්", "பாதணிகள்")],
                   ["School Shoes", "Slippers", "Bags"], ["සපත්තු", "සෙරෙප්පු", "බෑග්"], [], [RED, BLACK, ORANGE], (9, 20), "glass", "shoe"),
    "mobile": Trade("phone_shop", 8, 4, [("Mobile", "මොබයිල්", "மொபைல்"), ("Phone Shop", "ෆෝන් ෂොප්", "போன் ஷொப்"), ("Cellular", "සෙලියුලර්", "செலியுலர்")],
                    [("Mobile Phones & Repairs", "ජංගම දුරකථන අලුත්වැඩියාව", "கைத்தொலைபேசி திருத்தம்")], ["Sales", "Repairs", "Reload", "Tempered Glass", "Covers"],
                    ["අලුත්වැඩියාව", "රීලෝඩ්", "කවර"], [], [BLUE, PURPLE, BLACK, ORANGE], (9, 20.5), "glass", "phone"),
    "communication": Trade("phone_shop", 3, 6, [("Communication", "කොමියුනිකේෂන්", "கொமியுனிகேஷன்")], [("Photocopy, Printout & Laminating", "ඡායා පිටපත් හා මුද්‍රණ", "நிழற்பிரதி")],
                           ["Photocopy", "Scan", "Bill Payments", "Reload", "Laminating"], ["ඡායා පිටපත්", "බිල්පත් ගෙවීම්", "රීලෝඩ්"], [],
                           [YELLOW, BLUE, RED], (7.5, 20.5), "open", "phone"),
    "studio": Trade("phone_shop", 2, 0.7, [("Studio", "ස්ටුඩියෝ", "ஸ்டூடியோ"), ("Digital Studio", "ඩිජිටල් ස්ටුඩියෝ", "டிஜிட்டல் ஸ்டூடியோ")], [("Photography & Framing", "ඡායාරූප ශිල්පී", "புகைப்படம்")],
                    ["Weddings", "ID Photos", "Framing", "Video"], ["මංගල ඡායාරූප", "හැඳුනුම්පත් ඡායාරූප"], ["Camera_01", "hanging_picture_frame_01"], [BLACK, RED, BLUE], (8.5, 19.5), "glass", "camera"),
    "hardware": Trade("hardware", 5, 7, [("Hardware", "හාඩ්වෙයාර්", "ஹார்ட்வெயார்"), ("Hardware Stores", "හාඩ්වෙයාර් ස්ටෝර්ස්", "ஹார்ட்வெயார் ஸ்டோர்ஸ்")],
                      [("Building Materials", "ගොඩනැගිලි ද්‍රව්‍ය", "கட்டடப் பொருட்கள்")], ["Cement", "Steel", "PVC", "Paint", "Roofing Sheets", "Tools"], ["සිමෙන්ති", "කම්බි", "තීන්ත", "වහල තහඩු"],
                      ["cement_bag", "Drill_01", "metal_toolbox", "cross_pein_hammer"], [YELLOW, RED, BLUE, ORANGE], (7.5, 19), "open", "hammer"),
    "paint": Trade("hardware", 1.5, 0.8, [("Paint House", "පේන්ට් හවුස්", "பெயின்ட் ஹவுஸ்")], [("Paints & Colour Mixing", "තීන්ත වෙළඳසැල", "வண்ணப்பூச்சு")], ["Emulsion", "Enamel", "Wood Coats"],
                   ["තීන්ත", "වාර්නිෂ්"], ["spray_paint_bottles"], [WHITE, BLUE, RED], (8, 19), "open", "brush"),
    "aluminium": Trade("hardware", 1.2, 4, [("Aluminium", "ඇලුමිනියම්", "அலுமினியம்")], [("Doors, Windows & Partitions", "ඇලුමිනියම් දොර ජනෙල්", "கதவு, ஜன்னல்")],
                       ["Pantry Cupboards", "Doors", "Windows", "Ceiling"], ["දොර", "ජනෙල්", "පැන්ට්‍රි කබඩ්"], ["wooden_ladder"], [BLUE, WHITE, BLACK], (8, 18), "open", "window"),
    "welding": Trade("hardware", 0.6, 4, [("Steel Works", "ස්ටීල් වර්ක්ස්", "ஸ்டீல் வேர்க்ஸ்"), ("Welding Works", "වෙල්ඩින් වර්ක්ස්", "வெல்டிங் வேர்க்ஸ்")],
                     [("Gates, Grills & Roof Work", "ගේට්ටු, ග්‍රිල් හා වහල වැඩ", "கேட், கிரில்")], ["Gates", "Grills", "Roller Doors", "Hand Rails"], ["ගේට්ටු", "ග්‍රිල්", "රෝලර් දොර"],
                     ["combination_wrench"], [RED, BLUE, BLACK], (8, 18), "open", "gear"),
    "furniture": Trade("hardware", 2, 4, [("Furniture", "ෆර්නිචර්", "பர்னிச்சர்"), ("Furniture House", "ෆර්නිචර් හවුස්", "பர்னிச்சர் ஹவுஸ்")], [("Household Furniture", "ගෘහ භාණ්ඩ", "தளபாடங்கள்")],
                       ["Beds", "Sofas", "Dining Tables", "Wardrobes"], ["ඇඳන්", "සෝෆා", "අල්මාරි"], ["painted_wooden_table", "painted_wooden_cabinet"], [BROWN, RED, YELLOW], (8.5, 19.5), "glass", "chair"),
    "bakery": Trade("bakery", 6, 7, [("Bakers", "බේකර්ස්", "பேக்கர்ஸ்"), ("Bakery", "බේකරිය", "பேக்கரி"), ("Bake House", "බේක් හවුස්", "பேக் ஹவுஸ்")],
                    [("Bread, Buns, Cakes & Short Eats", "පාන්, බනිස්, කේක්", "பாண், பணிஸ், கேக்")], ["Bread", "Short Eats", "Cakes", "Tea"], ["පාන්", "බනිස්", "කේක්", "රෝල්ස්"],
                    ["croissant", "carrot_cake", "strawberry_chocolate_cake", "hamburger_buns"], [RED, YELLOW, ORANGE, BROWN], (5.5, 21), "glass", "cake"),
    "hotel": Trade("eating_house", 8, 7, [("Hotel", "හෝටලය", "ஹோட்டல்"), ("Family Restaurant", "ෆැමිලි රෙස්ටුරන්ට්", "பெமிலி ரெஸ்டூரண்ட்"), ("Food Corner", "ෆුඩ් කෝනර්", "பூட் கோர்னர்")],
                   [("Rice & Curry, Kottu, Hoppers", "බත්, කොත්තු, ආප්ප", "சோறு, கொத்து, ஆப்பம்")], ["Rice & Curry", "Kottu", "Fried Rice", "Hoppers", "String Hoppers"],
                   ["බත් පැකට්", "කොත්තු", "ආප්ප", "ඉඳිආප්ප"], ["tea_set_01", "pot_enamel_01"], [RED, YELLOW, GREEN, ORANGE], (6, 22.5), "open", "cup"),
    "cool_spot": Trade("eating_house", 4, 5, [("Cool Spot", "කූල් ස්පොට්", "கூல் ஸ்பொட்"), ("Juice Bar", "ජූස් බාර්", "ஜூஸ் பார்")], [("Fresh Juice & Ice Cream", "පලතුරු බීම හා අයිස්ක්‍රීම්", "பழச்சாறு, ஐஸ்கிரீம்")],
                       ["Fresh Juice", "Faluda", "Ice Cream", "Milk Shakes"], ["පලතුරු බීම", "ෆලූඩා", "අයිස්ක්‍රීම්"], ["food_lime_01", "bananas", "food_pomegranate_01"], [GREEN, ORANGE, PINK, YELLOW],
                       (8, 21.5), "open", "cup"),
    "cafe": Trade("eating_house", 2, 0.8, [("Cafe", "කැෆේ", "கபே")], [("Coffee & Short Eats", "කෝපි හා කෑම", "கோப்பி")], ["Coffee", "Submarines", "Burgers"], ["කෝපි", "බර්ගර්"],
                  ["hamburger_buns", "tea_set_01"], [BLACK, BROWN, WHITE], (9, 22), "glass", "cup"),
    "salon": Trade("salon", 5, 7, [("Salon", "සැලෝන්", "சலூன்"), ("Hair Dressers", "හෙයාර් ඩ්‍රෙසර්ස්", "ஹெயார் டிரெஸ்ஸர்ஸ்")], [("Gents Hair Cutting", "කොණ්ඩය කැපීම", "சிகை அலங்காரம்")],
                   ["Hair Cuts", "Shaving", "Facials", "Hair Colour"], ["කොණ්ඩා කැපීම", "රැවුල කැපීම"], ["BarberShopChair_01"], [BLUE, RED, BLACK], (8.5, 20.5), "glass", "scissors"),
    "beauty": Trade("salon", 4, 5, [("Bridal Salon", "බ්‍රයිඩල් සැලෝන්", "பிரைடல் சலூன்"), ("Beauty Care", "බියුටි කෙයාර්", "பியூட்டி கெயார்")], [("Ladies Beauty Salon", "කාන්තා රූපලාවන්‍යාගාරය", "அழகு நிலையம்")],
                    ["Bridal Dressing", "Facials", "Threading", "Rebonding"], ["මනාලියන් සැරසීම", "ෆේෂල්"], [], [PINK, PURPLE, BLACK], (9, 19), "glass", "flower"),
    "vegetables": Trade("vegetables", 6, 6, [("Fruit Centre", "ෆෘට් සෙන්ටර්", "புரூட் சென்டர்"), ("Vegetable Stall", "එළවළු කඩය", "காய்கறிக் கடை")],
                        [("Vegetables & Fruits", "එළවළු හා පලතුරු", "காய்கறி, பழங்கள்")], ["Vegetables", "Fruits", "Green Leaves"], ["එළවළු", "පලතුරු", "පලා වර්ග"],
                        ["bananas", "food_apple_01", "sweet_potato", "food_pomegranate_01", "food_avocado_01"], [GREEN, YELLOW, ORANGE], (6, 21), "open", "leaf"),
    "fish": Trade("vegetables", 2, 2.5, [("Fish Stall", "මාළු කඩය", "மீன் கடை"), ("Sea Foods", "සී ෆුඩ්ස්", "சீ பூட்ஸ்")], [("Fresh Fish Daily", "නැවුම් මාළු", "புதிய மீன்")], ["Seer", "Tuna", "Prawns"],
                  ["තෝරා", "කෙලවල්ලා", "ඉස්සෝ"], [], [BLUE, WHITE, TEAL], (6, 19), "open", "fish"),
    "chicken": Trade("vegetables", 2, 2.5, [("Chicken Shop", "චිකන් ෂොප්", "சிக்கன் ஷொப்"), ("Meat Shop", "මස් වෙළඳසැල", "இறைச்சிக் கடை")], [("Fresh Chicken & Eggs", "කුකුල් මස් හා බිත්තර", "கோழி, முட்டை")],
                     ["Whole Chicken", "Sausages", "Eggs"], ["කුකුල් මස්", "සොසේජස්", "බිත්තර"], [], [RED, YELLOW, WHITE], (7, 20), "open", "chicken"),
    "bookshop": Trade("books_shop", 4, 4, [("Book Shop", "පොත්හල", "புத்தகசாலை"), ("Book Centre", "බුක් සෙන්ටර්", "புக் சென்டர்")], [("Books & Stationery", "පොත්පත් හා ලිපි ද්‍රව්‍ය", "புத்தகங்கள்")],
                      ["School Books", "Stationery", "Gifts", "Photocopy"], ["අභ්‍යාස පොත්", "ලිපි ද්‍රව්‍ය", "තෑගි"], ["book_encyclopedia_set_01"], [BLUE, YELLOW, RED], (7.5, 20), "open", "book"),
    "printing": Trade("books_shop", 2, 1.2, [("Printers", "ප්‍රින්ටර්ස්", "பிரிண்டர்ஸ்"), ("Digital Print", "ඩිජිටල් ප්‍රින්ට්", "டிஜிட்டல் பிரிண்ட்")], [("Printing & Name Boards", "මුද්‍රණ හා නාම පුවරු", "அச்சகம்")],
                      ["Wedding Cards", "Banners", "Bill Books", "Name Boards"], ["මංගල පත්‍ර", "බැනර්", "බිල් පොත්"], [], [ORANGE, BLUE, BLACK], (8.5, 18.5), "glass", "book"),
    "gifts": Trade("books_shop", 3, 1.5, [("Gift Centre", "ගිෆ්ට් සෙන්ටර්", "கிப்ட் சென்டர்"), ("Fancy Goods", "ෆැන්සි භාණ්ඩ", "பேன்சி")], [("Gifts, Toys & Fancy Goods", "තෑගි හා සෙල්ලම් බඩු", "பரிசுப் பொருட்கள்")],
                   ["Toys", "Greeting Cards", "Fancy Jewellery"], ["සෙල්ලම් බඩු", "තෑගි"], ["football", "gamepad"], [PINK, RED, YELLOW], (9, 20), "glass", "gift"),
    "flora": Trade("books_shop", 1.2, 0.6, [("Flora", "ෆ්ලෝරා", "புளோரா"), ("Florist", "මල් සැල", "மலரகம்")], [("Wedding & Funeral Flowers", "මල් සැකසුම්", "மலர் அலங்காரம்")], ["Bouquets", "Wreaths", "Car Decoration"],
                   ["මල් කළඹ", "මල් වඩම්"], ["potted_plant_01"], [GREEN, PINK, WHITE], (7, 19), "open", "flower"),
    "pooja": Trade("books_shop", 1.5, 0.8, [("Pooja Bhanda", "පූජා භාණ්ඩ", "பூஜைப் பொருட்கள்")], [("Atapirikara & Offerings", "අටපිරිකර හා පූජා භාණ්ඩ", "பூஜைப் பொருட்கள்")], ["Atapirikara", "Oil Lamps", "Incense"],
                   ["අටපිරිකර", "පහන්", "හඳුන්කූරු"], ["brass_diya_lantern"], [YELLOW, ORANGE, RED], (7, 19.5), "open", "lamp"),
    "electricals": Trade("electronics", 4, 3, [("Electricals", "ඉලෙක්ට්‍රිකල්ස්", "எலக்ட்ரிக்கல்ஸ்"), ("Light House", "ලයිට් හවුස්", "லைட் ஹவுஸ்")], [("Electrical Goods & Repairs", "විදුලි උපකරණ", "மின்சாதனங்கள்")],
                         ["Bulbs", "Wire", "Fans", "Motor Winding"], ["බල්බ", "වයර්", "පංකා"], ["ceiling_fan", "desk_lamp_arm_01"], [YELLOW, BLUE, RED], (8, 19.5), "open", "bolt"),
    "electronics": Trade("electronics", 3, 1, [("Electronics", "ඉලෙක්ට්‍රොනික්ස්", "எலக்ட்ரோனிக்ஸ்"), ("Home Appliances", "හෝම් ඇප්ලයන්ස්", "ஹோம் அப்ளையன்ஸ்")], [("TV, Fridge & Washing Machines", "රූපවාහිනී, ශීතකරණ", "தொலைக்காட்சி, குளிர்சாதனப்பெட்டி")],
                         ["Televisions", "Fridges", "Easy Payments"], ["රූපවාහිනී", "ශීතකරණ", "පහසු ගෙවීම්"], ["television_02", "Television_01"], [RED, BLUE, BLACK], (9, 19.5), "glass", "bolt"),
    "computers": Trade("electronics", 2.5, 1.2, [("Computers", "කොම්පියුටර්ස්", "கொம்பியூட்டர்ஸ்"), ("IT Solutions", "අයි ටී සොලූෂන්ස්", "ஐ டி சொலூஷன்ஸ்")], [("Computers, Laptops & CCTV", "පරිගණක හා CCTV", "கணினி")],
                       ["Laptops", "Repairs", "CCTV", "Printers"], ["පරිගණක", "අලුත්වැඩියාව"], ["classic_laptop"], [BLUE, BLACK, GREEN], (9, 19), "glass", "computer"),
    "tyres": Trade("tyre_shop", 2, 3, [("Tyre House", "ටයර් හවුස්", "டயர் ஹவுஸ்"), ("Tyre Centre", "ටයර් සෙන්ටර්", "டயர் சென்டர்")], [("Tyres, Tubes & Punctures", "ටයර්, ටියුබ්, පැච්", "டயர், டியூப்")],
                   ["Wheel Alignment", "Balancing", "Tubeless", "Batteries"], ["ටයර්", "බැටරි", "පැච් දැමීම"], ["old_tyre"], [YELLOW, RED, BLACK], (7.5, 19.5), "open", "tyre"),
    "garage": Trade("tyre_shop", 2, 7, [("Motors", "මෝටර්ස්", "மோட்டர்ஸ்"), ("Auto Care", "ඔටෝ කෙයාර්", "ஓட்டோ கெயார்"), ("Auto Service", "ඔටෝ සර්විස්", "ஓட்டோ சேர்விஸ்")],
                    [("Vehicle Repairs & Service", "වාහන අලුත්වැඩියාව", "வாகனத் திருத்தம்")], ["Service", "Hybrid Repairs", "Scan", "Tinkering", "Painting"], ["සර්විස්", "ටින්කරින්", "පේන්ටින්"],
                    ["combination_wrench", "oil_tin"], [RED, BLUE, BLACK, YELLOW], (8, 18.5), "open", "wrench"),
    "spares": Trade("tyre_shop", 3, 3, [("Auto Parts", "ඔටෝ පාට්ස්", "ஓட்டோ பார்ட்ஸ்"), ("Motor Stores", "මෝටර් ස්ටෝර්ස්", "மோட்டர் ஸ்டோர்ஸ்")], [("Vehicle Spare Parts", "වාහන අමතර කොටස්", "வாகன உதிரிப்பாகங்கள்")],
                    ["Three-Wheel", "Motorcycle", "Oil", "Batteries"], ["ත්‍රීවීල්", "මෝටර් සයිකල්", "ඔයිල්"], ["oil_tin", "lubricant_spray"], [RED, YELLOW, BLUE], (8, 19), "open", "gear"),
    "cushion": Trade("tyre_shop", 0.8, 2.5, [("Cushion Works", "කුෂන් වර්ක්ස්", "குஷன் வேர்க்ஸ்")], [("Seat Covers & Hoods", "සීට් කවර හා හුඩ්", "சீட் கவர்")], ["Seat Covers", "Hoods", "Carpets"], ["සීට් කවර", "හුඩ්"],
                     [], [RED, BLUE, YELLOW], (8, 18.5), "open", "chair"),
    "jeweller": Trade("jeweller", 4, 0.3, [("Jewellers", "ජුවලර්ස්", "ஜுவலர்ஸ்"), ("Gold House", "ගෝල්ඩ් හවුස්", "கோல்ட் ஹவுஸ்")], [("22 Carat Gold Jewellery", "රන් ආභරණ", "தங்க நகைகள்")], ["22 Carat", "Wedding Rings", "Repairs"],
                      ["රන් ආභරණ", "මංගල මුදු"], [], [RED, BLACK, PURPLE, YELLOW], (9.5, 18.5), "glass", "gem"),
    "office": Trade("office", 4, 1.5, [("Lands", "ලෑන්ඩ්ස්", "லேண்ட்ஸ்"), ("Associates", "ඇසෝසියේට්ස්", "அசோசியேட்ஸ்"), ("Travels", "ට්‍රැවල්ස්", "டிராவல்ஸ்")], [("Lands, Houses & Vehicles", "ඉඩම්, නිවාස, වාහන", "காணி, வீடு, வாகனம்")],
                    ["Land Sales", "House Plans", "Insurance", "Visa"], ["ඉඩම්", "නිවාස සැලසුම්", "රක්ෂණ"], [], [BLUE, GREEN, WHITE], (9, 17.5), "glass", "key"),
    "tuition": Trade("office", 2.5, 2.5, [("Institute", "ආයතනය", "கல்வி நிறுவனம்"), ("Education Centre", "අධ්‍යාපන මධ්‍යස්ථානය", "கல்வி நிலையம்")], [("Grade 6 to A/L Classes", "6 ශ්‍රේණියේ සිට උසස් පෙළ දක්වා", "வகுப்புகள்")],
                     ["Maths", "Science", "English", "ICT"], ["ගණිතය", "විද්‍යාව", "ඉංග්‍රීසි"], ["book_encyclopedia_set_01"], [BLUE, YELLOW, RED], (14, 20), "wall", "book"),
    "driving": Trade("office", 1, 1, [("Driving School", "රියදුරු පාසල", "சாரதிப் பயிற்சிப் பாடசாலை")], [("Learn to Drive", "රියදුරු පුහුණුව", "சாரதிப் பயிற்சி")], ["Light Vehicles", "Three-Wheel", "Motorcycle"], ["සැහැල්ලු වාහන", "ත්‍රීවීල්"],
                     [], [RED, YELLOW, WHITE], (8, 17.5), "glass", "car"),
    "laundry": Trade("office", 1.2, 0.8, [("Laundry", "ලොන්ඩරි", "லோண்டரி")], [("Wash, Dry & Press", "රෙදි සේදීම හා මැදීම", "சலவையகம்")], ["Dry Cleaning", "Pressing"], ["රෙදි මැදීම"], [], [BLUE, TEAL, WHITE], (8, 19), "glass", "shirt"),
    "agro": Trade("hardware", 0.8, 2, [("Agro", "ඇග්‍රෝ", "அக்ரோ")], [("Seeds, Fertiliser & Animal Food", "බීජ, පොහොර, සත්ත්ව ආහාර", "விதை, உரம்")], ["Seeds", "Fertiliser", "Pots"], ["බීජ", "පොහොර"], ["compost_bags", "planter_pot_clay"],
                  [GREEN, YELLOW], (8, 18.5), "open", "leaf"),
    "pets": Trade("vegetables", 1, 1.2, [("Aquarium", "ඇක්වේරියම්", "அக்வேரியம்"), ("Pet Shop", "පෙට් ෂොප්", "பெட் ஷொப்")], [("Fish, Birds & Pet Food", "විසිතුරු මසුන් හා කුරුල්ලෝ", "செல்லப்பிராணிகள்")], ["Aquariums", "Bird Cages", "Pet Food"],
                  ["විසිතුරු මසුන්", "සත්ත්ව ආහාර"], [], [BLUE, ORANGE, GREEN], (9, 20), "glass", "fish"),
    "tiles": Trade("hardware", 1, 1, [("Tile Gallery", "ටයිල් ගැලරි", "டைல் கேலரி"), ("Bathware", "බාත්වෙයාර්", "பாத்வெயார்")], [("Tiles & Bathroom Fittings", "ටයිල් හා නාන කාමර උපාංග", "டைல்ஸ்")], ["Floor Tiles", "Taps", "Basins"],
                   ["ටයිල්", "කරාම"], [], [WHITE, BLACK, BLUE], (8.5, 18.5), "glass", "window"),
    "bicycle": Trade("tyre_shop", 0.8, 1.2, [("Cycle Stores", "සයිකල් ස්ටෝර්ස්", "சைக்கிள் ஸ்டோர்ஸ்")], [("Bicycles, Parts & Repairs", "බයිසිකල් හා අමතර කොටස්", "துவிச்சக்கரவண்டி")], ["Bicycles", "Tyres", "Repairs"], ["බයිසිකල්", "ටයර්"],
                     [], [RED, BLUE, GREEN], (8, 18.5), "open", "tyre"),
    "gym": Trade("office", 1, 0.8, [("Fitness Centre", "ෆිට්නස් සෙන්ටර්", "பிட்னஸ் சென்டர்")], [("Gents & Ladies Gym", "ශරීර සුවතා මධ්‍යස්ථානය", "உடற்பயிற்சி நிலையம்")], ["Cardio", "Weights", "Zumba"], ["ව්‍යායාම"], [], [BLACK, RED, YELLOW],
                 (5.5, 22), "wall", "bolt"),
}
VACANT = [("To Let", "කුලියට දීමට ඇත", "வாடகைக்கு"), ("For Rent", "කුලියට දීමට", "வாடகைக்கு விடப்படும்")]

# Which trade a kind from the map data, or a word in the name, belongs to; the first that fits.
KINDS = [
    ("clinic", ["hospital", "clinic", "doctor", "health_care", "dental", "medical_service", "medical lab", "diagnostic lab", "outpatient", "diagnostic", "medical", "channel"]),
    ("pharmacy", ["pharmacy", "pharmac", "phamacy", "osusala"]), ("ayurveda", ["ayurved", "weda", "osu", "herbal", "complementary", "wellness", "yoga"]),
    ("optician", ["optic", "optom", "eye", "vision"]), ("bakery", ["bakery", "bakers", "bake", "cake", "pastry", "sweets", "dessert", "perera & sons", "perera and sons"]),
    ("tyres", ["tyre", "tire", "wheel", "batter"]), ("bicycle", ["bicycle", "cycle store"]), ("spares", ["spare", "auto part", "accessor", "vehicle_parts", "car_parts", "lubricant", "exhaust", "radiator"]),
    ("supermarket", ["supermarket", "keells", "keels", "cargil", "food city", "arpico", "sathosa", "warehouse_club", "department_store", "laugfs super"]),
    ("furniture", ["furnitur", "furnt", "furnish", "wood", "teak", "timber", "saw mill", "mattress", "carpent"]), ("cushion", ["cushion", "curtain"]),
    ("garage", ["automotive", "vehicle_service", "car_repair", "motor", "auto", "garage", "car care", "car wash", "hybrid", "vehicle", "auto_dealer", "moto"]),
    ("beauty", ["beauty", "bridal", "bride", "cosmetic", "lashes", "skin"]), ("salon", ["salon", "saloon", "hair", "barber", "tattoo", "tatoo", "personal_or_beauty"]),
    ("studio", ["photo", "studio", "camera", "wedding"]), ("mobile", ["mobile", "mobi", "phone", "cellular", "dialog", "mobitel", "hutch", "teleshop", "telecom", "airtel"]),
    ("computers", ["computer", "laptop", "software", "it solution", "technolog", "cctv", "pc "]), ("electricals", ["electrical", "light", "solar", "electric"]),
    ("electronics", ["electronic", "singer", "abans", "damro", "softlogic", "appliance"]), ("driving", ["driving", "driver training"]),
    ("jeweller", ["jewel", "gold", "gem"]), ("shoes", ["shoe", "footwear", "bata", "bag"]), ("tailor", ["tailor", "sewing", "garment"]),
    ("textiles", ["textile", "fashion", "cloth", "apparel", "saree", "t-shirt", "boutique", "dress", "wear", "baby"]), ("paint", ["paint"]), ("tiles", ["tile", "bathware", "rocell"]),
    ("aluminium", ["alumin", "glass"]), ("welding", ["steel", "iron", "welding", "engineer", "metal", "industrial"]),
    ("hardware", ["hardware", "building", "construction", "roof", "manufactur"]), ("printing", ["print", "advertis", "packag", "graphic", "design", "media"]),
    ("bookshop", ["book", "library", "stationer"]), ("flora", ["flora", "flower", "orchid", "florist", "nursery plant", "plant"]), ("pooja", ["pooja"]), ("gifts", ["gift", "toy", "fancy", "hobby", "art"]),
    ("fish", ["fish market", "seafood"]), ("pets", ["pet", "aquari", "animal", "aqua"]), ("chicken", ["meat", "chicken", "butcher"]), ("vegetables", ["vegetable", "fruit", "economic cent"]),
    ("agro", ["agro", "farm", "fertili"]), ("cool_spot", ["juice", "ice cream", "cool", "smoothie"]), ("cafe", ["cafe", "café", "coffee", "pizza", "burger"]),
    ("hotel", ["restaurant", "hotel", "eatery", "kitchen", "food", "canteen", "resort", "lodging", "villa", "guest", "bar", "wine", "alcohol", "reception"]),
    ("gym", ["gym", "fitness", "sport", "stadium"]), ("tuition", ["school", "learning", "education", "college", "institute", "academy", "campus", "tutor", "montessori", "kindergarten", "university"]),
    ("laundry", ["laundr", "clean"]), ("communication", ["communication", "post office"]), ("office", ["bank", "office", "service", "company", "travel", "estate", "financ", "insur", "tour", "holding", "government", "consult"]),
    ("grocery", ["grocer", "store", "super", "trader", "shopping", "food_and_beverage", "general", "convenience"]),
]

# Brands on the boards that makers give to shops. All invented.
BRANDS = [("MIHIRA", "මිහිර", "Ceylon Tea", "ලංකා තේ", RED), ("RIVI COLA", "රිවි කෝලා", "Chilled!", "සිසිල්", RED), ("SANDARU", "සඳරු", "Milk Powder", "කිරිපිටි", BLUE), ("LIMKO", "ලිම්කෝ", "Lime Drink", "දෙහි බීම", GREEN),
          ("TELLO", "ටෙලෝ", "Reload Here", "රීලෝඩ්", PURPLE), ("NETCEL", "නෙට්සෙල්", "4G SIM", "සිම් පත්", ORANGE), ("OSANDA", "ඔසඳ", "Bath Soap", "සබන්", PINK), ("KIRULA", "කිරුළ", "Cream Crackers", "ක්‍රීම් ක්‍රැකර්", YELLOW),
          ("DAVASA", "දවස", "Newspaper", "පුවත්පත", WHITE), ("PURAWARA", "පුරවර", "Cement", "සිමෙන්ති", GREEN), ("RANTEL", "රන්ටෙල්", "Phone Cards", "දුරකථන", BLUE), ("WIDULI", "විදුලි", "LED Bulbs", "බල්බ", YELLOW),
          ("GINI", "ගිනි", "LP Gas", "ගෑස්", BLUE), ("SUPIPI", "සුපිපි", "Ice Cream", "අයිස්ක්‍රීම්", PINK), ("SAVIYA", "සවිය", "Engine Oil", "එන්ජින් ඔයිල්", BLACK), ("HELA RASA", "හෙළ රස", "Spices", "කුළුබඩු", ORANGE)]

# How towns and roads are written on road name boards: English word at the end, Sinhala, Tamil.
