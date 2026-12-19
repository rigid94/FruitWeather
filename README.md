# FruitWeather

The forecast, rain radar and storm alerts on the GTA VI phone, as a [FruitBasket](https://github.com/hadobedo/FruitBasket) app.

> **Don't rely on FruitWeather as your only warning.** It works only while GTA VI and the app are running, and alerts can
> arrive late or not at all. Keep phone emergency alerts or a NOAA Weather Radio on.

## What it does

- **Now**: temperature, feels like, wind, humidity and the sky, with the top alert for your place.
- **Forecast**: the next 24 hours with a temperature and rain chart, or 7 days.
- **Radar**: the last hour of rain and snow, animated, on a drawn map. Three zooms. US only.
- **Alerts**: every active NWS alert for your first place's county and zone. US only.
- **Toasts**: warnings (and, by default, tornado and severe thunderstorm watches) whose area comes within 5 miles of
  your first place, checked every minute while the game runs. Each storm toasts once; again only if its threat is raised.
  Settings change what toasts.

Outside the US the forecast comes from Open-Meteo, and Radar and Alerts say they cover the US only.

## Privacy

Places are typed in (a US ZIP code or town, or a city anywhere) and kept only in the app's settings on the console.
No IP location. US places are looked up in tables built into the app; a search outside the US asks Open-Meteo's
geocoding service for the name. The weather servers receive the coordinates of your first place to answer. The app's
log never holds a place's name or coordinates. Requests carry the User-Agent `FruitWeather/0.1.1 (FruitBasket phone app)`.

## Credits

- Data from the [National Weather Service](https://www.weather.gov/). Not affiliated with or endorsed by it.
- Outside the US, [weather data by Open-Meteo.com](https://open-meteo.com/) (CC BY 4.0), used under its free non-commercial terms (this app is free, with no ads or accounts); place names from GeoNames.
- US places, ZIP codes and map lines: US Census Bureau (public domain).
- BearSSL (MIT), stb_image (public domain), DejaVu Sans (font, Bitstream Vera licence).

## Build

On Windows, in WSL (Ubuntu with clang, the PS5 payload SDK in /opt/ps5-payload-sdk, python3-pil, python3-numpy), with
FruitBasket v0.3.4's source next to this folder as `fruitbasket-v0.3.4-official` (or `FRUITBASKET=`):

    wsl -d Ubuntu-24.04 -- sh wsl-build.sh test release check
    wsl -d Ubuntu-24.04 -- sh wsl-build.sh live      # one real request to each server

`build/install-fruitweather.elf` installs it; send it with GTA VI closed.
Test triggers (empty files in the app's folder): `sample` (a made-up alert marked TEST), `probetoast`, `probe`.

GPL-3.0, see LICENSE.
