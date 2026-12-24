"""Download the Overture Maps layers for the play area into data/raw."""
import duckdb

from config import EAST, NORTH, OVERTURE_RELEASE, RAW, SOUTH, WEST

LAYERS = [
    ("buildings", "building"),
    ("places", "place"),
    ("transportation", "segment"),
    ("transportation", "connector"),
    ("base", "land_use"),
    ("base", "water"),
    ("base", "land"),
    ("base", "infrastructure"),
    ("base", "land_cover"),
]
PAD = 0.004  # degrees, so features that cross the edge are complete

con = duckdb.connect()
con.execute("INSTALL spatial; LOAD spatial; INSTALL httpfs; LOAD httpfs;")
con.execute("SET s3_region='us-west-2'; SET memory_limit='4GB'; SET threads=6;")
RAW.mkdir(parents=True, exist_ok=True)
for theme, kind in LAYERS:
    out = RAW / f"{kind}.parquet"
    if out.exists():
        print(kind, "cached")
        continue
    src = f"s3://overturemaps-us-west-2/release/{OVERTURE_RELEASE}/theme={theme}/type={kind}/*"
    con.execute(f"""
        COPY (SELECT * REPLACE (ST_AsWKB(geometry) AS geometry)
              FROM read_parquet('{src}', hive_partitioning=1)
              WHERE bbox.xmin < {EAST + PAD} AND bbox.xmax > {WEST - PAD}
                AND bbox.ymin < {NORTH + PAD} AND bbox.ymax > {SOUTH - PAD})
        TO '{out}' (FORMAT PARQUET)""")
    n = con.execute(f"SELECT count(*) FROM '{out}'").fetchone()[0]
    print(kind, n, flush=True)
