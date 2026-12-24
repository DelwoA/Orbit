"""Download the open fonts for shop signs and the interface from Google Fonts into data/raw/fonts."""
import urllib.parse
import urllib.request

from config import RAW

URL = "https://raw.githubusercontent.com/google/fonts/main/ofl/"
FONTS = ["anton/Anton-Regular.ttf", "bebasneue/BebasNeue-Regular.ttf", "poppins/Poppins-Bold.ttf", "poppins/Poppins-SemiBold.ttf",
         "poppins/Poppins-Medium.ttf", "oswald/Oswald[wght].ttf", "montserrat/Montserrat[wght].ttf", "gemunulibre/GemunuLibre[wght].ttf",
         "yaldevi/Yaldevi[wght].ttf", "sticknobills/StickNoBills[wght].ttf", "abhayalibre/AbhayaLibre-ExtraBold.ttf",
         "notosanssinhala/NotoSansSinhala[wdth,wght].ttf", "archivoblack/ArchivoBlack-Regular.ttf", "lobster/Lobster-Regular.ttf",
         "pacifico/Pacifico-Regular.ttf", "rubik/Rubik[wght].ttf"]

if __name__ == "__main__":
    folder = RAW / "fonts"
    folder.mkdir(parents=True, exist_ok=True)
    for font in FONTS:
        out = folder / font.split("/")[1].replace("[", "_").replace("]", "").replace(",", "_")
        if not out.exists():
            out.write_bytes(urllib.request.urlopen(URL + urllib.parse.quote(font), timeout=60).read())
        print(out.name)
