"""Download roads and points of interest from OpenStreetMap (Overpass API) into data/raw."""
import json
import time
import urllib.parse
import urllib.request

from config import RAW

URL = "https://overpass-api.de/api/interpreter"
QUERIES = {
    "osm_roads": '[out:json][timeout:90][bbox:6.762,79.890,6.831,79.998];way["highway"];out body geom;',
    "osm_poi": '[out:json][timeout:90][bbox:6.766,79.894,6.827,79.994];(nwr["shop"];nwr["amenity"];nwr["tourism"];nwr["office"];'
               'nwr["leisure"];nwr["man_made"];nwr["historic"];nwr["natural"~"water|wetland|tree"];nwr["landuse"];'
               'nwr["highway"~"bus_stop|traffic_signals|crossing|street_lamp"];nwr["barrier"];nwr["healthcare"];);out center tags;',
}


def ask(query):
    """The free server is often busy, so try a few times."""
    body = urllib.parse.urlencode({"data": query}).encode()
    for attempt in range(6):
        try:
            answer = json.load(urllib.request.urlopen(urllib.request.Request(URL, body, {"User-Agent": "map-tool/1.0"}), timeout=120))
            if answer["elements"]:
                return answer
        except (OSError, ValueError) as err:
            print("  busy, trying again:", err)
        time.sleep(10 * (attempt + 1))
    raise SystemExit("The Overpass server gave no answer. Try again later.")


if __name__ == "__main__":
    RAW.mkdir(parents=True, exist_ok=True)
    for name, query in QUERIES.items():
        out = RAW / f"{name}.json"
        if not out.exists():
            out.write_text(json.dumps(ask(query)))
        print(name, len(json.loads(out.read_text())["elements"]))
