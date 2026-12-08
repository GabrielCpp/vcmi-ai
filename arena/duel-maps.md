# Duel maps

The duel ladder plays six generated 72 x 72 maps for two players without water.
`runs/` holds them, so a fresh checkout makes them again from the map generator in `vcmi-mapgen`:

```bash
for seed in 201 202 203 204 205 206; do
  uv run python -m vcmi_mapgen.cli generate --seed $seed --size 72 --players 2 --no-water --renderers vmap
  mkdir -p ../vcmi-ai/runs/maps/duel && cp out/ppmap_s${seed}_72/ppmap_s${seed}_72.vmap ../vcmi-ai/runs/maps/duel/
done
```

The ladder:

```bash
python3 arena/ladder.py --maps runs/maps/duel/*.vmap --ai Vanguard Nullkiller2 --out runs/<name>
```
