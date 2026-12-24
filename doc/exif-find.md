# exif-find

`tools/exif-find.cpp` lists pictures by capture month and GPS position, reading them in parallel.
It is built and installed when exiv2 is found (CMake option `USE_EXIV2`, default `ON`).

```sh
exif-find [options] DIR...
```

| option | meaning |
|---|---|
| `--from YYYY[-MM]` | first month (inclusive) |
| `--to YYYY[-MM]` | last month (inclusive; a bare year means December) |
| `--near LAT,LON,KM` | within `KM` kilometres of the point |
| `--bbox S,W,N,E` | inside the box, in degrees |
| `--gps` / `--nogps` | only pictures with / without a position |
| `--undated` | only pictures without any usable date |
| `-l` | long output: path, date, source (`e` EXIF, `n` file name), latitude, longitude |
| `-j N` | worker threads (default: number of CPUs) |
| `-C FILE` | cache of path, size, mtime and metadata; repeated queries are instant |

The date is `DateTimeOriginal`, `DateTimeDigitized` or `DateTime`, else a `YYYY-MM-DD_HH-MM-SS_` or
`YYYYMMDD_HHMMSS` part of the file name. The file mtime is never used. Only JPEG and HEIC are read
for EXIF, other picture types count as undated and without a position.

Matching paths go to stdout, one per line; counts and errors go to stderr.

```sh
exif-find --from 2024-05 --to 2024-09 --near 47.37,8.54,10 -C ~/.cache/exif-find ~/Pictures
```
