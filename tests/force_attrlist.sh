#!/bin/bash

ARCHIVE="mount/archivo_test.txt"

echo "Contenido principal" > "$ARCHIVE"

for i in $(seq 1 20); do
  setfattr -n "user.DosStream.flujo_numero_$i" -v "Contenido del flujo $i" "$ARCHIVE"
done

getfattr -d "$ARCHIVE" | head -n 20
