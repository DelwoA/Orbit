"""Made-up brands and everyday words for packets, posters and those boards that could not be read on the street photos."""

NAMES = ["Mihira", "Sandaru", "Dilmi", "Ridma", "Hasara", "Tharuka", "Senuri", "Kavindi", "Nethmi", "Osanda", "Ruvini", "Lakmal", "Pasan", "Yasas", "Isuri", "Vihanga"]
SI = ["මිහිර", "සඳරු", "දිල්මි", "රිද්ම", "හසර", "තාරුකා", "සෙනුරි", "කවිඳි", "නෙත්මි", "ඔසඳ", "රුවිනි", "ලක්මල්", "පසන්", "යසස්", "ඉසුරි", "විහඟ"]
# What a packet holds: (words, Sinhala words, picture or None, hue)
FOOD = [("Cream Crackers", "ක්‍රීම් ක්‍රැකර්", "croissant", 0.12), ("Milk Powder", "කිරිපිටි", None, 0.58), ("Ceylon Tea", "ලංකා තේ", "tea_set_01", 0.03),
        ("Chilli Powder", "මිරිස් කුඩු", None, 0.0), ("Curry Powder", "තුනපහ", "food_ginger_01", 0.09), ("Red Rice", "රතු හාල්", None, 0.02),
        ("Noodles", "නූඩ්ල්ස්", None, 0.10), ("Coconut Milk", "පොල් කිරි", None, 0.33), ("Lime Drink", "දෙහි බීම", "food_lime_01", 0.28),
        ("Apple Juice", "ඇපල් යුෂ", "food_apple_01", 0.98), ("Pomegranate", "දෙළුම්", "food_pomegranate_01", 0.94), ("Banana Chips", "කෙසෙල් චිප්ස්", "bananas", 0.14),
        ("Tapioca Chips", "මඤ්ඤොක්කා", "sweet_potato", 0.06), ("Butter Cake", "බටර් කේක්", "carrot_cake", 0.11), ("Soya Meat", "සෝයා මීට්", None, 0.04),
        ("Dhal", "පරිප්පු", None, 0.08), ("Sugar", "සීනි", None, 0.55), ("Avocado", "අලිගැටපේර", "food_avocado_01", 0.25)]
CARE = [("Bath Soap", "සබන්", None, 0.90), ("Washing Powder", "රෙදි සෝදන කුඩු", None, 0.60), ("Dish Wash", "පිඟන් සෝදන", "multi_cleaner_bottle", 0.30),
        ("Shampoo", "ෂැම්පූ", None, 0.78), ("Tooth Paste", "දන්තාලේප", None, 0.52), ("Baby Cream", "ළදරු ක්‍රීම්", None, 0.93), ("Balm", "බාම්", None, 0.34),
        ("Vitamin C", "විටමින් සී", None, 0.08), ("Bandage", "වෙළුම් පටි", None, 0.0), ("Herbal Oil", "බෙහෙත් තෙල්", None, 0.29)]
THINGS = [("Smart Phone", "", None, 0.6), ("LED Bulb", "බල්බ", "lightbulb_01", 0.15), ("Drill Set", "", "Drill_01", 0.16), ("Engine Oil", "එන්ජින් ඔයිල්", "oil_tin", 0.02),
          ("Spray Paint", "", "spray_paint_bottles", 0.72), ("Exercise Book", "අභ්‍යාස පොත", None, 0.62), ("Tool Kit", "", "metal_toolbox", 0.99), ("Head Phones", "", None, 0.0)]

# For a board of this kind: what stands on it in large letters (English, Sinhala), what in small ones, and what it may show.
TRADES = {
    "grocery": ([("Grocery", "සිල්ලර බඩු"), ("Stores", "වෙළඳසැල"), ("Super Mart", "සුපර් මාර්ට්")], ["Rice  Dhal  Spices", "සහල්  පරිප්පු  කුළුබඩු", "Open 7 days"], ["long_life_food", "food_apple_01", "bananas"]),
    "supermarket": ([("Super Market", "සුපිරි වෙළඳසැල"), ("Food Centre", "ආහාර මධ්‍යස්ථානය")], ["Fresh every day", "Open 7 days"], ["food_pomegranate_01", "bananas"]),
    "pharmacy": ([("Pharmacy", "ෆාමසි")], ["Medicine  Baby care", "බෙහෙත් වර්ග"], ["medical_box"]),
    "medical": ([("Medical Centre", "වෛද්‍ය මධ්‍යස්ථානය"), ("Laboratory", "රසායනාගාරය")], ["Doctors every evening", "ECG  Blood tests"], ["medical_box"]),
    "textiles": ([("Fashion", "විලාසිතා"), ("Textiles", "රෙදිපිළි"), ("Tailors", "ටේලර්ස්")], ["Sarees  Shirts  Kids", "ලමා ඇඳුම්"], []),
    "phone_shop": ([("Mobile", "ජංගම දුරකථන"), ("Communication", "සන්නිවේදන")], ["Reload  Repair  Covers", "Photocopy  Printout  Laminating"], []),
    "hardware": ([("Hardware", "හාඩ්වෙයාර්"), ("Paint Centre", "තීන්ත"), ("Steel & Roofing", "වහල තහඩු")], ["Cement  Steel  PVC  Tools", "සිමෙන්ති  කම්බි  තීන්ත"], ["Drill_01", "spray_paint_bottles", "metal_toolbox"]),
    "bakery": ([("Bakery", "බේකරි"), ("Cake House", "කේක්")], ["Bread  Buns  Cakes", "පාන්  බනිස්"], ["croissant", "carrot_cake", "strawberry_chocolate_cake"]),
    "eating_house": ([("Hotel", "හෝටලය"), ("Rice & Curry", "බත් සහ ව්‍යංජන"), ("Kottu", "කොත්තු"), ("Juice Bar", "පලතුරු බීම")], ["Kottu  Fried rice  Hoppers", "බත්  ආප්ප  කොත්තු", "Short eats  Tea"], ["tea_set_01", "hamburger_buns", "croissant"]),
    "salon": ([("Salon", "සැලෝන්"), ("Beauty Care", "රූපලාවන")], ["Hair  Facials  Bridal", "කොණ්ඩා කැපීම"], []),
    "vegetables": ([("Fresh Fruit", "එළවළු පලතුරු")], ["Fresh every day"], ["bananas", "food_apple_01"]),
    "books_shop": ([("Book Shop", "පොත් සාප්පුව"), ("Printing", "මුද්‍රණ")], ["School books  Gifts", "අභ්‍යාස පොත්"], ["book_encyclopedia_set_01", "stationery_supplies"]),
    "electronics": ([("Electricals", "විදුලි උපකරණ"), ("Computers", "පරිගණක")], ["Sales  Repairs", "අලුත්වැඩියාව"], ["television_02", "ceiling_fan", "classic_laptop"]),
    "tyre_shop": ([("Tyre Centre", "ටයර් වැඩපළ")], ["Wheel alignment  Tyres", "ටයර්  බැටරි"], ["old_tyre"]),
    "vehicles": ([("Auto Service", "වාහන සේවා"), ("Motor Spares", "අමතර කොටස්"), ("Car Wash", "වාහන සේදීම"), ("Cushion Works", "කුෂන් වැඩපළ")], ["Wash  Service  Repair", "Brakes  Clutch  Tyres"], ["old_tyre", "oil_tin", "combination_wrench"]),
    "furniture": ([("Furniture", "ගෘහ භාණ්ඩ")], ["Beds  Chairs  Tables"], ["painted_wooden_table", "WoodenChair_01"]),
    "optician": ([("Opticians", "ඇස් කණ්ණාඩි")], ["Eye tests every day"], []),
    "jeweller": ([("Jewellers", "ස්වර්ණාභරණ")], ["22 carat gold"], []),
    "shoes": ([("Shoe Shop", "පාවහන්")], ["Shoes  Sandals  Bags"], []),
    "bank": ([("Bank", "බැංකුව"), ("Leasing", "ලීසිං")], ["Savings  Loans  Leasing", "ණය  ඉතුරුම්"], []),
    "office": ([("Lands", "ඉඩම්"), ("Lawyers", "නීතිඥ"), ("Travels", "ට්‍රැවල්ස්")], ["Office hours 9 to 5"], []),
    "school": ([("Tuition Classes", "උපකාරක පන්ති"), ("Pre School", "පෙර පාසල"), ("English", "ඉංග්‍රීසි")], ["Grade 6 to 11", "නව පන්ති ආරම්භය"], ["book_encyclopedia_set_01"]),
    "fuel": ([("Fuel", "ඉන්ධන")], ["Petrol  Diesel"], []),
    "temple": ([("Temple", "විහාරය")], [], []),
    "other": ([("Land for Sale", "ඉඩම් විකිණීමට"), ("Tuition Classes", "උපකාරක පන්ති"), ("Driving School", "රියදුරු පාසල"), ("Aluminium", "ඇලුමිනියම්"),
               ("Photocopy", "ඡායා පිටපත්"), ("House for Rent", "නිවස කුලියට"), ("Glass Works", "වීදුරු වැඩ"), ("Welding", "වෑල්ඩින්")], ["Piliyandala", "Kesbewa", "පිළියන්දල", "කැස්බෑව"], []),
}
