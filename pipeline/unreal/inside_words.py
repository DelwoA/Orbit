"""Words for the goods inside the shops: products in Sinhala, Tamil and English, and invented brands. No brand here is a real one that we know of.

Joined letters such as those of "ක්‍රීම්" need a zero width joiner (U+200D).
"""

BRANDS = [("Hasara", "හසර", "ஹசர"), ("Ridmi", "රිද්මි", "ரித்மி"), ("Osanda", "ඔසඳ", "ஒசந்த"), ("Nethula", "නෙතුල", "நெதுல"), ("Dewmini", "දෙව්මිණි", "தெவ்மினி"),
          ("Thisara", "තිසර", "திசர"), ("Vinuki", "විනුකි", "வினுகி"), ("Kurulu", "කුරුලු", "குருலு"), ("Mal Pethi", "මල් පෙති", "மல் பெதி"), ("Nil Diya", "නිල් දිය", "நில் தியா"),
          ("Ran Kendi", "රන් කෙණ්ඩි", "ரன் கெண்டி"), ("Three Palms", "තල් තුන", "மூன்று பனை"), ("Sun Bird", "සන් බර්ඩ්", "சன் பேர்ட்"), ("Hansika", "හංසිකා", "ஹன்சிகா"),
          ("Golden Oru", "රන් ඔරු", "ரன் ஒரு"), ("Pahan", "පහන්", "பஹன்"), ("Sevana", "සෙවණ", "செவன"), ("Yasodi", "යසෝදි", "யசோதி"), ("Menuki", "මෙනුකි", "மெனுகி"), ("Boralu", "බොරලු", "பொரலு")]

# picture, two colours of the pack, weight, English, Sinhala, Tamil
FOOD = [
    ("tea", "#7a1f10", "#d8a12c", "200 g", "Ceylon Tea", "ලංකා තේ", "இலங்கைத் தேயிலை"), ("tea", "#145a32", "#e8c65a", "400 g", "Leaf Tea", "තේ කොළ", "தேயிலை"),
    ("tea", "#b71c1c", "#f6d365", "100 g", "Tea Dust", "තේ කුඩු", "தேயிலைத் தூள்"), ("milk", "#1258a8", "#e9f3fc", "400 g", "Milk Powder", "කිරිපිටි", "பால்மா"),
    ("milk", "#c62828", "#fff3e0", "400 g", "Full Cream Milk", "යොදය සහිත කිරිපිටි", "முழு ஆடைப் பால்மா"), ("milk", "#2e7d32", "#f1f8e9", "1 kg", "Milk Powder", "කිරිපිටි", "பால்மா"),
    ("chilli", "#b71c1c", "#ffca28", "100 g", "Chilli Powder", "මිරිස් කුඩු", "மிளகாய்த் தூள்"), ("chilli", "#d84315", "#fff8e1", "250 g", "Chilli Pieces", "කෑලි මිරිස්", "மிளகாய்த் துண்டுகள்"),
    ("curry", "#8d4a10", "#ffd54f", "100 g", "Curry Powder", "තුනපහ", "கறித்தூள்"), ("curry", "#5d2e0c", "#ff9800", "100 g", "Roasted Curry Powder", "බැදපු තුනපහ", "வறுத்த கறித்தூள்"),
    ("turmeric", "#f59f00", "#7a3b00", "50 g", "Turmeric Powder", "කහ කුඩු", "மஞ்சள் தூள்"), ("pepper", "#37474f", "#cfd8dc", "50 g", "Pepper Powder", "ගම්මිරිස් කුඩු", "மிளகுத் தூள்"),
    ("rice", "#0d7a4f", "#fffde7", "1 kg", "Rice Flour", "සහල් පිටි", "அரிசி மா"), ("rice", "#8e1b3a", "#fff0f3", "700 g", "String Hopper Flour", "ඉඳිආප්ප පිටි", "இடியப்ப மா"),
    ("grain", "#6d4c41", "#ffecb3", "400 g", "Kurakkan Flour", "කුරක්කන් පිටි", "குரக்கன் மா"), ("rice", "#1565c0", "#e3f2fd", "1 kg", "White Sugar", "සුදු සීනි", "வெள்ளைச் சீனி"),
    ("rice", "#00838f", "#ffffff", "400 g", "Table Salt", "මේස ලුණු", "மேசை உப்பு"), ("soya", "#33691e", "#ffcc80", "90 g", "Soya Meat", "සෝයා මීට්", "சோயா மீட்"),
    ("soya", "#a63c06", "#ffe0b2", "90 g", "Soya Curry", "සෝයා කරිය", "சோயா கறி"), ("coconut", "#1b7a3d", "#f1fff4", "300 g", "Coconut Milk Powder", "පොල් කිරි පිටි", "தேங்காய்ப் பால் மா"),
    ("papadam", "#f9a825", "#7b1fa2", "60 g", "Papadam", "පපඩම්", "பப்படம்"), ("grain", "#bf360c", "#ffe0b2", "500 g", "Red Dhal", "පරිප්පු", "பருப்பு"),
    ("grain", "#827717", "#f9fbe7", "500 g", "Chick Peas", "කඩල", "கடலை"), ("grain", "#33691e", "#f1f8e9", "500 g", "Green Gram", "මුං ඇට", "பயறு"),
    ("chips", "#e65100", "#ffeb3b", "80 g", "Cassava Chips", "මඤ්ඤොක්කා චිප්ස්", "மரவள்ளி சிப்ஸ்"), ("chips", "#c2185b", "#ffeb3b", "50 g", "Potato Chips", "අල චිප්ස්", "உருளைக்கிழங்கு சிப்ஸ்"),
    ("chips", "#2e7d32", "#ffee58", "50 g", "Banana Chips", "කෙසෙල් චිප්ස්", "வாழைக்காய் சிப்ஸ்"), ("murukku", "#6a1b9a", "#ffca28", "150 g", "Murukku", "මුරුක්කු", "முறுக்கு"),
    ("murukku", "#ad1457", "#ffe082", "200 g", "Bite Mix", "බයිට් මික්ස්", "பைட் மிக்ஸ்"), ("dates", "#4e342e", "#ffcc80", "500 g", "Dates", "රට ඉඳි", "பேரீச்சம்பழம்"),
    ("cereal", "#0277bd", "#fff59d", "300 g", "Corn Flakes", "කෝන් ෆ්ලේක්ස්", "கோர்ன் ஃபிளேக்ஸ்"), ("coffee", "#3e2723", "#d7b98e", "100 g", "Coffee Powder", "කෝපි කුඩු", "கோப்பித் தூள்"),
    ("malt", "#e65100", "#4e2a14", "400 g", "Malted Drink", "මෝල්ට් පානය", "மோல்ட் பானம்"), ("jelly", "#d81b60", "#fce4ec", "100 g", "Jelly Crystals", "ජෙලි", "ஜெலி"),
    ("custard", "#fbc02d", "#c62828", "100 g", "Custard Powder", "කස්ටර්ඩ් පිටි", "கஸ்டர்ட் மா"), ("rice", "#5e35b1", "#ede7f6", "400 g", "Wheat Flour", "තිරිඟු පිටි", "கோதுமை மா"),
]
NOODLES = [("noodles", "#c62828", "#ffd54f", "75 g", "Chicken Noodles", "චිකන් නූඩ්ල්ස්", "சிக்கன் நூடுல்ஸ்"), ("noodles", "#2e7d32", "#fff176", "75 g", "Vegetable Noodles", "එළවළු නූඩ්ල්ස්", "மரக்கறி நூடுல்ஸ்"),
           ("noodles", "#ef6c00", "#fff8e1", "400 g", "Family Noodles", "පවුලේ නූඩ්ල්ස්", "குடும்ப நூடுல்ஸ்"), ("noodles", "#6a1b9a", "#ffe082", "75 g", "Kottu Noodles", "කොත්තු නූඩ්ල්ස්", "கொத்து நூடுல்ஸ்"),
           ("noodles", "#1565c0", "#ffee58", "350 g", "Rice Noodles", "සහල් නූඩ්ල්ස්", "அரிசி நூடுல்ஸ்"), ("soya", "#558b2f", "#fff3e0", "90 g", "Cuttlefish Soya", "දැල්ලෝ රස සෝයා", "கணவாய் சோயா")]
BISCUITS = [("cracker", "#c62828", "#ffe9a8", "190 g", "Cream Crackers", "ක්‍රීම් ක්‍රැකර්", "கிரீம் கிராக்கர்"), ("round", "#1565c0", "#fff3d6", "80 g", "Marie", "මාරි", "மேரி"),
            ("puff", "#4e2a14", "#f2c078", "200 g", "Chocolate Puff", "චොකලට් පෆ්", "சொக்லேட் பஃப்"), ("puff", "#fbc02d", "#2e7d32", "200 g", "Lemon Puff", "ලෙමන් පෆ්", "லெமன் பஃப்"),
            ("round", "#a1500a", "#ffe0a3", "85 g", "Ginger Biscuits", "ඉඟුරු බිස්කට්", "இஞ்சி பிஸ்கட்"), ("round", "#6a1b9a", "#f8e1ff", "100 g", "Milk Shorties", "කිරි බිස්කට්", "பால் பிஸ்கட்"),
            ("wafer", "#d81b60", "#ffe3ee", "85 g", "Strawberry Wafers", "ස්ට්‍රෝබෙරි වේෆර්ස්", "ஸ்ட்ரோபெரி வேஃபர்ஸ்"), ("wafer", "#3e2723", "#e6b57e", "85 g", "Chocolate Wafers", "චොකලට් වේෆර්ස්", "சொக்லேட் வேஃபர்ஸ்"),
            ("cracker", "#00796b", "#fff6d5", "125 g", "Vegetable Crackers", "එළවළු ක්‍රැකර්", "மரக்கறி கிராக்கர்"), ("round", "#ef6c00", "#fff3d6", "100 g", "Nice", "නයිස්", "நைஸ்"),
            ("puff", "#c2185b", "#fff0d9", "100 g", "Custard Cream", "කස්ටර්ඩ් ක්‍රීම්", "கஸ்டர்ட் கிரீம்"), ("cracker", "#283593", "#ffe9a8", "230 g", "Family Crackers", "ෆැමිලි ක්‍රැකර්", "ஃபெமிலி கிராக்கர்")]
CARE = [("bubbles", "#0d47a1", "#e3f2fd", "1 kg", "Washing Powder", "රෙදි සෝදන කුඩු", "சலவைத் தூள்"), ("flower", "#7b1fa2", "#f3e5f5", "500 g", "Washing Powder", "රෙදි සෝදන කුඩු", "சலவைத் தூள்"),
        ("lime", "#558b2f", "#fff9c4", "400 g", "Dish Wash Bar", "පිඟන් සෝදන සබන්", "பாத்திர சவர்க்காரம்"), ("flower", "#ec407a", "#fff0f6", "100 g", "Baby Powder", "ළදරු පවුඩර්", "குழந்தை பவுடர்"),
        ("plain", "#ad1457", "#fce4ec", "8 pads", "Napkins", "සනීපාරක්ෂක තුවා", "சுகாதாரத் துவாய்"), ("plain", "#0288d1", "#e1f5fe", "24 pcs", "Baby Diapers", "ළදරු නැපි", "குழந்தை நாப்கின்"),
        ("bubbles", "#00897b", "#e0f2f1", "500 g", "Scouring Powder", "මැදුම් කුඩු", "துலக்கும் தூள்"), ("plain", "#455a64", "#eceff1", "100 pcs", "Facial Tissues", "ටිෂූ", "டிஷ்யூ")]
SOAPS = [("flower", "#d81b60", "#fff", "100 g", "Rose Soap", "රෝස සබන්", "ரோஜா சவர்க்காரம்"), ("leaf", "#2e7d32", "#fff", "90 g", "Herbal Soap", "ඖෂධීය සබන්", "மூலிகை சவர்க்காரம்"),
         ("wood", "#8d5a2b", "#ffe9c4", "100 g", "Sandalwood Soap", "සඳුන් සබන්", "சந்தன சவர்க்காரம்"), ("bubbles", "#1976d2", "#fff", "75 g", "Baby Soap", "ළදරු සබන්", "குழந்தை சவர்க்காரம்"),
         ("lime", "#9e9d24", "#fff", "100 g", "Lime Soap", "දෙහි සබන්", "எலுமிச்சை சவர்க்காரம்"), ("leaf", "#ef6c00", "#fff8e1", "115 g", "Turmeric Soap", "කහ සබන්", "மஞ்சள் சவர்க்காரம்"),
         ("bubbles", "#c62828", "#fff", "110 g", "Laundry Soap", "රෙදි සබන්", "சலவைச் சவர்க்காரம்"), ("plain", "#f9a825", "#5d1010", "45 sticks", "Safety Matches", "ගිනිපෙට්ටි", "தீப்பெட்டி"),
         ("plain", "#283593", "#fff", "8 pcs", "Candles", "ඉටිපන්දම්", "மெழுகுவர்த்தி"), ("leaf", "#1b5e20", "#ffeb3b", "10 coils", "Mosquito Coils", "මදුරු දඟර", "கொசுவர்த்தி")]
TUBES = [("plain", "#c62828", "#ffffff", "120 g", "Tooth Paste", "දන්තාලේප", "பற்பசை"), ("leaf", "#2e7d32", "#ffffff", "75 g", "Herbal Tooth Paste", "ඖෂධීය දන්තාලේප", "மூலிகைப் பற்பசை"),
         ("plain", "#1565c0", "#ffffff", "160 g", "Gel Tooth Paste", "ජෙල් දන්තාලේප", "ஜெல் பற்பசை"), ("flower", "#6a1b9a", "#ffd54f", "20 sticks", "Incense Sticks", "හඳුන්කූරු", "ஊதுபத்தி"),
         ("wood", "#8d4a10", "#ffecb3", "20 sticks", "Sandal Incense", "සඳුන් හඳුන්කූරු", "சந்தன ஊதுபத்தி"), ("plain", "#ad1457", "#ffffff", "50 g", "Fairness Cream", "මුහුණු ක්‍රීම්", "முக கிரீம்")]
WRAPS = [("tomato", "#c62828", "#fff3e0", "400 g", "Tomato Sauce", "තක්කාලි සෝස්", "தக்காளி சோஸ்"), ("chilli", "#bf360c", "#ffe082", "340 g", "Chilli Sauce", "මිරිස් සෝස්", "மிளகாய் சோஸ்"),
         ("fruit", "#ad1457", "#fff8e1", "450 g", "Mixed Fruit Jam", "මිශ්‍ර පලතුරු ජෑම්", "கலப்பு பழ ஜாம்"), ("fruit", "#ef6c00", "#fffde7", "450 g", "Woodapple Jam", "දිවුල් ජෑම්", "விளாம்பழ ஜாம்"),
         ("coconut", "#2e7d32", "#fffde7", "750 ml", "Coconut Oil", "පොල්තෙල්", "தேங்காய் எண்ணெய்"), ("plain", "#4e342e", "#ffecb3", "350 ml", "Coconut Vinegar", "පොල් විනාකිරි", "தேங்காய் வினாகிரி"),
         ("plain", "#212121", "#ffeb3b", "350 ml", "Soya Sauce", "සෝයා සෝස්", "சோயா சோஸ்"), ("fish", "#0d47a1", "#ffeb3b", "425 g", "Canned Mackerel", "ටින් මාළු", "டின் மீன்"),
         ("fish", "#b71c1c", "#fff8e1", "425 g", "Jack Mackerel", "ලින්න මාළු", "டின் மீன்"), ("butter", "#fbc02d", "#1565c0", "250 g", "Margarine", "මාගරින්", "மாஜரின்"),
         ("butter", "#1565c0", "#fff59d", "500 g", "Fat Spread", "මේද තලපය", "கொழுப்பு பூச்சு"), ("honey", "#e08e0b", "#4a2503", "350 g", "Kithul Treacle", "කිතුල් පැණි", "கித்துள் பாணி"),
         ("leaf", "#1b5e20", "#f9fbe7", "200 ml", "Hair Oil", "හිසකෙස් තෙල්", "கூந்தல் எண்ணெய்"), ("flower", "#6a1b9a", "#fce4ec", "180 ml", "Shampoo", "ෂැම්පූ", "ஷாம்பு"),
         ("bubbles", "#0277bd", "#fffde7", "500 ml", "Dish Wash Liquid", "පිඟන් සේදුම් දියර", "பாத்திரம் கழுவும் திரவம்"), ("plain", "#283593", "#fff", "500 ml", "Floor Cleaner", "පොළොව පිරිසිදු කරන දියර", "தரை சுத்திகரிப்பான்"),
         ("milk", "#0288d1", "#fff", "390 g", "Condensed Milk", "උකු කිරි", "டின்பால்")]
DRINKS = [("cola", "#b71c1c", "#ffffff", "400 ml", "Cola", "කෝලා", "கோலா"), ("orange", "#ef6c00", "#fff9c4", "400 ml", "Orange Drink", "දොඩම් බීම", "ஆரஞ்சு பானம்"),
          ("lime", "#2e7d32", "#f9fbe7", "400 ml", "Lime Soda", "දෙහි සෝඩා", "எலுமிச்சை சோடா"), ("cream", "#8e24aa", "#fff", "1.5 L", "Cream Soda", "ක්‍රීම් සෝඩා", "கிரீம் சோடா"),
          ("ginger", "#8d5a10", "#fff3c4", "400 ml", "Ginger Beer", "ඉඟුරු බීම", "இஞ்சி பானம்"), ("fruit", "#ad1457", "#fff", "1 L", "Fruit Punch", "පලතුරු බීම", "பழ பானம்"),
          ("water", "#0277bd", "#e1f5fe", "1 L", "Drinking Water", "පානීය ජලය", "குடிநீர்"), ("water", "#00695c", "#e0f7fa", "500 ml", "Spring Water", "උල්පත් ජලය", "ஊற்று நீர்"),
          ("milk", "#d84315", "#fffde7", "180 ml", "Flavoured Milk", "රසකළ කිරි", "சுவையூட்டிய பால்"), ("fruit", "#f9a825", "#1b5e20", "500 ml", "Mango Nectar", "අඹ යුෂ", "மாம்பழச் சாறு")]
SACHETS = [(p[0], p[1], p[2], w, *p[4:]) for p, w in ((WRAPS[13], "6 ml"), (CARE[0], "20 g"), (FOOD[31], "10 g"), (FOOD[6], "15 g"), (WRAPS[14], "10 ml"), (FOOD[3], "18 g"), (FOOD[8], "15 g"), (FOOD[27], "20 g"),
           (FOOD[32], "15 g"), (SOAPS[2], "10 g"), (FOOD[10], "10 g"), (BISCUITS[2], "15 g"))]
RICE = [("rice", "#1b5e20", "#fffde7", "5 kg", "Samba Rice", "සම්බා හාල්", "சம்பா அரிசி"), ("rice", "#b71c1c", "#fff8e1", "5 kg", "Red Raw Rice", "රතු කැකුළු හාල්", "சிவப்பு பச்சையரிசி"),
        ("rice", "#0d47a1", "#ffffff", "10 kg", "White Nadu", "සුදු නාඩු හාල්", "வெள்ளை நாடு அரிசி"), ("rice", "#e65100", "#fffde7", "5 kg", "Keeri Samba", "කීරි සම්බා", "கீரி சம்பா")]

MEDICINE = [("Parawell 500", "Paracetamol Tablets BP 500 mg", "100 tablets"), ("Amoxiwell 250", "Amoxicillin Capsules 250 mg", "10 x 10 capsules"), ("Cetiwell", "Cetirizine Tablets 10 mg", "30 tablets"),
            ("Omerwell 20", "Omeprazole Capsules 20 mg", "14 capsules"), ("Glucawell 500", "Metformin Tablets 500 mg", "100 tablets"), ("Losawell 50", "Losartan Tablets 50 mg", "30 tablets"),
            ("Atorwell 10", "Atorvastatin Tablets 10 mg", "30 tablets"), ("C-Vitora", "Vitamin C 500 mg chewable", "20 tablets"), ("Ferrowell Kid", "Iron and Folic Acid Syrup", "100 ml"), ("Kofwell", "Cough Linctus", "100 ml"),
            ("Orawell Salts", "Oral Rehydration Salts", "20.5 g x 10"), ("Diclowell Gel", "Diclofenac Gel 1%", "30 g"), ("Salbuwell", "Salbutamol Inhaler 100 mcg", "200 doses"), ("Bandawell", "Elastic Bandage 10 cm", "1 roll"),
            ("Plastawell", "Adhesive Plasters", "100 strips"), ("Cottawell", "Absorbent Cotton Wool BP", "50 g"), ("Zinwella", "Zinc and Multivitamin", "30 capsules"), ("Calciwell D3", "Calcium with Vitamin D3", "30 tablets"),
            ("Eyewella", "Eye Drops 0.5%", "10 ml"), ("Glovewell", "Latex Examination Gloves", "100 pcs"), ("Dermawell", "Hydrocortisone Cream 1%", "15 g"), ("Antawell", "Antacid Suspension", "170 ml")]
HERBAL = [("Suwa Balm", "සුව බාම්", "சுவ தைலம்"), ("Nimba Oil", "කොහොඹ තෙල්", "வேப்பெண்ணெய்"), ("Peyawa", "ආයුර්වේද පේයාව", "ஆயுர்வேத பேயா"), ("Kola Kenda", "කොළ කැඳ", "கொல கெந்த")]

PHONES = ["Zeluna S3", "Vexo 12", "Vexo 12 Pro", "Orvi A20", "Zeluna Lite", "Kiro 5G", "Kiro Note", "Orvi Max"]
ACCESSORIES = ["Fast Charger 20W", "USB-C Cable 1 m", "Earphones", "Screen Glass 9H", "Power Bank 10000", "Memory Card 64 GB", "Car Charger", "Bluetooth Buds", "OTG Adapter", "Phone Holder", "Data Cable 2 m", "Selfie Stick"]
PAINTS = [("Kolora", "Emulsion Paint", "ඉමල්ෂන් තීන්ත", "#1565c0"), ("Sithara", "Outdoor Paint", "කාලගුණ ආවරණ", "#c62828"), ("Bithusiri", "Wall Filler", "බිත්ති පිරවුම්", "#2e7d32"), ("Kolora", "Enamel Paint", "එනමල් තීන්ත", "#ef6c00"),
          ("Sithara", "Wood Varnish", "වාර්නිෂ්", "#6d4c41"), ("Teran", "Roof Paint", "වහල තීන්ත", "#8e1b1b"), ("Teran", "Anti Rust Primer", "මලකඩ නාශක", "#455a64"), ("Bithusiri", "Water Proofer", "ජල ආරක්ෂිත", "#00838f")]
HARDWARE = ["LED Bulb 9 W", "LED Bulb 12 W", "Socket Outlet 13 A", "Door Lock Set", "Wall Plugs 6 mm", "Wood Screws 40 mm", "Wire Nails 2 in", "Circuit Breaker 16 A", "Tap 1/2 in", "PVC Glue", "Hinges 3 in", "Sanding Discs", "Extension Cord", "Silicone Sealant"]
OILS = [("Enduro 20W-50", "Motor Cycle Oil", "#c62828"), ("Enduro 15W-40", "Diesel Engine Oil", "#1565c0"), ("Glide ATF", "Transmission Fluid", "#6a1b9a"), ("Stopline DOT 4", "Brake Fluid", "#f9a825"), ("Coolway", "Radiator Coolant", "#2e7d32"), ("Greasol", "Multi Purpose Grease", "#ef6c00")]
APPLIANCES = [("Rice Cooker 1.8 L", "බත් පිසින උදුන"), ("Electric Kettle", "විදුලි කේතලය"), ("Blender 1.5 L", "බ්ලෙන්ඩරය"), ("Dry Iron", "ඉස්තිරික්කය"), ("Table Fan 16 in", "මේස පංකාව"), ("Gas Cooker", "ගෑස් උදුන"),
              ("Hot Plate", "විදුලි උදුන"), ("Speaker Set", "ස්පීකර්"), ("LED TV 32 in", "රූපවාහිනිය"), ("Water Heater", "ජල තාපකය")]
BOOKS = [("ගණිතය", "11 ශ්‍රේණිය"), ("විද්‍යාව", "10 ශ්‍රේණිය"), ("ඉතිහාසය", "9 ශ්‍රේණිය"), ("English Grammar", "Grade 8"), ("ජන කතා", "ළමා පොත"), ("ගම් මඬුල්ල", "නවකතාව"), ("Past Papers", "O/L Maths"), ("கணிதம்", "தரம் 10"), ("සිංහල ව්‍යාකරණ", "සාමාන්‍ය පෙළ"),
         ("Scholarship", "Model Papers"), ("නිල් අහස", "කෙටි කතා"), ("Dictionary", "English Sinhala"), ("ඉංග්‍රීසි", "7 ශ්‍රේණිය"), ("Cookery", "Village Recipes"), ("பூமி", "சிறுகதைகள்"), ("තොරතුරු තාක්ෂණය", "උසස් පෙළ")]
MENU = [("බත් සහ ව්‍යංජන", "Rice and Curry", 380), ("චිකන් බත්", "Chicken Rice", 550), ("කොත්තු", "Kottu", 600), ("ෆ්‍රයිඩ් රයිස්", "Fried Rice", 650), ("පරාටා", "Paratha", 80), ("රොල්ස්", "Rolls", 120), ("පැටිස්", "Patties", 100),
        ("කිරි තේ", "Milk Tea", 100), ("ප්ලේන් ටී", "Plain Tea", 40), ("ඉඳිආප්ප", "String Hoppers", 20), ("ආප්ප", "Hoppers", 40), ("බිත්තර ආප්ප", "Egg Hopper", 100)]
SALON = [("කොණ්ඩය කැපීම", "Hair Cut", 600), ("රැවුල බෑම", "Shave", 400), ("ළමා කොණ්ඩා", "Kids Cut", 450), ("ඩයි කිරීම", "Hair Colour", 1500), ("හිස සම්බාහනය", "Head Massage", 800), ("ෆේෂල්", "Facial", 2200), ("ස්ට්‍රේටනින්", "Straightening", 6500)]
