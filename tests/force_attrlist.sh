#!/bin/bash

ARCHIVE="mount/test_arch.txt"

echo "Contenido principal" > "$ARCHIVE"

for i in $(seq 1 200); do
  setfattr -n "user.DosStream.flujo_numero_$i" -v "Contenido del flujo $i" "$ARCHIVE"
done

getfattr -d "$ARCHIVE" | head -n 20
