"""Which of the rendered shop rooms stands behind a shop front, chosen by what the shop sells."""
import re

# The order is the layer number in rooms.png. blender/shops.py renders them.
ROOMS = ["grocery", "supermarket", "pharmacy", "textiles", "phone_shop", "hardware", "bakery", "eating_house",
         "salon", "vegetables", "books_shop", "electronics", "tyre_shop", "office", "shoes", "jeweller"]

# The first room with a word that is part of the shop's name or kind. Names say more than the kinds in the map data, so they are asked first.
WORDS = [
    ("pharmacy", ["pharma", "medical", "medicare", "osusala", "clinic", "hospital", "doctor", "health", "dental", "ayurved", "drug", "optic", "eye care", "laborator", "ෆාමසි",
                  "ඔසුසල", "ඇස්"]),
    ("jeweller", ["jewel", "gold", "gem", "pawn", "ස්වර්ණ", "රත්"]),
    ("shoes", ["shoe", "footwear", "bata", "dsi", "පාවහන්"]),
    ("salon", ["salon", "saloon", "beauty", "hair", "barber", "spa", "cosmetic", "bridal", "සැලෝන්", "රූපලාවන"]),
    ("bakery", ["bake", "bakers", "cake", "pastry", "sweet", "perera & sons", "බේකරි"]),
    ("tyre_shop", ["tyre", "tire", "auto", "motor", "vehicle", "car", "garage", "battery", "wheel", "service centre", "cushion", "spares",
                   "ටයර්", "අමතර කොටස්"]),
    ("supermarket", ["supermarket", "keells", "cargills", "food city", "arpico", "sathosa", "spar", "department store", "warehouse club"]),
    ("phone_shop", ["mobile", "phone", "communication", "telecom", "dialog", "mobitel", "hutch", "airtel", "studio", "photo", "සන්නිවේදන",
                    "දුරකථන", "ස්ටුඩියෝ"]),
    ("electronics", ["electron", "electric", "computer", "singer", "abans", "damro", "softlogic", "tv", "technolog", "industrial", "විදුලි"]),
    ("books_shop", ["book", "print", "stationer", "toy", "gift", "flower", "library", "art", "පොත්", "මල්"]),
    ("vegetables", ["vegetable", "fruit", "fish", "meat", "chicken", "butcher", "farm", "seafood", "එළවළු", "මාළු"]),
    ("hardware", ["hardware", "paint", "tile", "steel", "cement", "building", "construction", "glass", "timber", "plumb", "furniture", "home service",
                  "aluminium", "iron", "manufacturer", "engineer", "හාඩ්වෙයාර්", "ගෘහ භාණ්ඩ"]),
    ("textiles", ["textile", "fashion", "cloth", "apparel", "tailor", "garment", "saree", "boutique", "රෙදි", "ටේලර්ස්"]),
    ("grocery", ["super", "food and beverage", "grocer", "සිල්ලර"]),
    ("eating_house", ["restaurant", "hotel", "cafe", "eatery", "pizza", "kfc", "kitchen", "food", "rice", "juice", "tea", "bar", "cool spot", "හෝටල",
                      "තේ", "කූල්"]),
    ("office", ["bank", "office", "financ", "insur", "service", "consult", "travel", "institute", "school", "preschool", "kindergarten", "college", "gym", "sport", "fitness", "theat", "academy", "education", "learning",
                "company", "real estate", "agency", "leasing"]),
]


def has(text, word):
    """Latin words count from their start, and short ones only whole, so "tea" is not found in "steak" or "team"."""
    if word[0] > "\u0d80":
        return word in text
    return re.search(rf"(?<![a-z]){re.escape(word)}" + (r"s?(?![a-z])" if len(word) < 4 else ""), text) is not None


def room_of(name, kind=""):
    """Layer number of the room for a shop. `name` may hold both languages."""
    for text in (name.lower(), (kind or "").lower().replace("_", " ")):
        for room, words in WORDS:
            if any(has(text, w) for w in words):
                return ROOMS.index(room)
    return ROOMS.index("grocery")
