# C710 Offline Atlas (first standalone version)

This is a separate application for the Mio C710 / Windows CE 4.2. It does **not** modify `C710auto.c`, `C710_GPS.c`, or the existing launcher's behavior. The root-level `C710map.c` is picked up by the repository's existing build workflow as `C710map.exe`.

## Build the Brașov map pack on your PC

The map pack is prepared on a Windows PC; the C710 needs no internet connection. Python 3 is required, with no additional packages:

1. Download `c710_map_pack.py` from this branch to a folder on your PC.
2. Open Command Prompt in that folder and run: `python c710_map_pack.py`
3. The script downloads **OpenStreetMap vector data** for a bounded Brașov area and creates `c710_brasov.c7m`.
4. Copy the file to `\Storage Card\Maps\brasov.c7m` on the device. Create the `Maps` folder if needed.
5. Download `C710map.exe` from the `C710-programs` artifact of the GitHub Actions run for this branch and copy it to the SD card.
6. Launch `C710map.exe` from File Explorer. Tap + / - to zoom, drag to pan; the GPS receiver is scanned for NMEA RMC data.

The initial version covers the Brașov city area (approx. 45.55–45.75 N, 25.42–25.78 E). The map program is independent and is not yet a launcher tile; add it as an optional custom tile later if desired. The map data pack is capped for the C710's limited memory. This first version draws streets, major roads, railways, water, green areas, buildings, and named point markers; labels appear at closer zoom.

## Data and attribution

Map data is retrieved from the OpenStreetMap Overpass API for personal map-pack creation. It is not a request for or redistribution of rendered tiles from the standard OSM tile service. OpenStreetMap data is licensed under the Open Database License (ODbL) 1.0. Attribution: **Map data © OpenStreetMap contributors, ODbL 1.0**. Keep this attribution with the device and any redistributed map pack. See <https://www.openstreetmap.org/copyright>.

The first release is a technical prototype. Overpass availability and local OSM coverage vary; retry later if the service is busy. It is an offline reference, not a safety-certified navigation system. The Brasov–Bucharest corridor is not included in this initial city pack.
