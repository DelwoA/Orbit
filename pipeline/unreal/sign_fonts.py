"""Download the open fonts (SIL Open Font License) that the boards are lettered with, and their licence texts.

They come from the Google Fonts repository. The boards are pictures, so no font file goes into the game.
Usage: uv run --with fonttools python unreal/sign_fonts.py
"""
import sys
import urllib.parse
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from config import WORK

URL = "https://raw.githubusercontent.com/google/fonts/main/ofl/"
FOLDER = WORK / "unreal" / "signs" / "fonts"
FONTS = {
    "sinhala": ["abhayalibre/AbhayaLibre-ExtraBold.ttf", "abhayalibre/AbhayaLibre-Bold.ttf", "gemunulibre/GemunuLibre[wght].ttf",
                "yaldevi/Yaldevi[wght].ttf", "sticknobills/StickNoBills[wght].ttf", "notosanssinhala/NotoSansSinhala[wdth,wght].ttf",
                "notoserifsinhala/NotoSerifSinhala[wdth,wght].ttf"],
    "tamil": ["notosanstamil/NotoSansTamil[wdth,wght].ttf", "notoseriftamil/NotoSerifTamil[wdth,wght].ttf", "catamaran/Catamaran[wght].ttf",
              "muktamalar/MuktaMalar-ExtraBold.ttf", "baloothambi2/BalooThambi2[wght].ttf", "coiny/Coiny-Regular.ttf", "hindmadurai/HindMadurai-Bold.ttf"],
    "latin": ["anton/Anton-Regular.ttf", "bebasneue/BebasNeue-Regular.ttf", "poppins/Poppins-Bold.ttf", "poppins/Poppins-ExtraBoldItalic.ttf",
              "poppins/Poppins-Medium.ttf", "oswald/Oswald[wght].ttf", "montserrat/Montserrat[wght].ttf", "archivoblack/ArchivoBlack-Regular.ttf",
              "archivonarrow/ArchivoNarrow[wght].ttf", "lobster/Lobster-Regular.ttf", "pacifico/Pacifico-Regular.ttf", "rubik/Rubik[wght].ttf",
              "arimo/Arimo[wght].ttf", "playfairdisplay/PlayfairDisplay[wght].ttf", "cinzel/Cinzel[wght].ttf",
              "greatvibes/GreatVibes-Regular.ttf", "kaushanscript/KaushanScript-Regular.ttf", "bungee/Bungee-Regular.ttf", "righteous/Righteous-Regular.ttf",
              "alfaslabone/AlfaSlabOne-Regular.ttf", "russoone/RussoOne-Regular.ttf", "orbitron/Orbitron[wght].ttf", "overpass/Overpass[wght].ttf",
              "rye/Rye-Regular.ttf", "passionone/PassionOne-Bold.ttf"],
}


def file_name(path):
    return path.split("/")[1].replace("[", "_").replace("]", "").replace(",", "_")


def mend_sinhala(font):
    """Three of the Sinhala fonts join the long o (\u0ddd) to the sign of the short one, so that a word loses its hook. The right sign is in the font.
    Gives how many rules were changed."""
    mended = 0
    for lookup in font["GSUB"].table.LookupList.Lookup if "sinMatraAa.virama" in font.getGlyphOrder() else []:
        for table in lookup.SubTable:
            for ligature in getattr(getattr(table, "ExtSubTable", table), "ligatures", {}).get("sinMatraAa", []):
                if ligature.Component == ["sinVirama"] and ligature.LigGlyph != "sinMatraAa.virama":
                    ligature.LigGlyph = "sinMatraAa.virama"
                    mended += 1
    return mended


if __name__ == "__main__":
    from fontTools.ttLib import TTFont

    FOLDER.mkdir(parents=True, exist_ok=True)
    for path in [p for group in FONTS.values() for p in group]:
        for source, out in ((path, FOLDER / file_name(path)), (path.split("/")[0] + "/OFL.txt", FOLDER / (path.split("/")[0] + "_OFL.txt"))):
            if out.exists():
                continue
            try:
                out.write_bytes(urllib.request.urlopen(URL + urllib.parse.quote(source), timeout=60).read())
            except OSError as why:
                print(source, why)
    for path in FONTS["sinhala"]:
        font = TTFont(FOLDER / file_name(path))
        if mend_sinhala(font):
            font.save(FOLDER / file_name(path))
    print(len(list(FOLDER.glob("*.ttf"))), "fonts in", FOLDER)
