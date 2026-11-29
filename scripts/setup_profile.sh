#!/usr/bin/env bash
# Creates the BoilerBulk profile (weight, goal, targets) and an optional
# list of external foods you've eaten outside the dining hall.

set -e

DIR="${XDG_CONFIG_HOME:-$HOME/.config}/dining-planner"
OUT="$DIR/profile.json"
FOOD_OUT="$DIR/external_food.json"
num='^[0-9]+([.][0-9]+)?$'

read -r -p "Weight in kg: " kg
[[ $kg =~ $num ]] || { echo "weight must be a number" >&2; exit 1; }

read -r -p "Goal (cut/maintain/bulk): " goal
goal=$(echo "$goal" | tr '[:upper:]' '[:lower:]')

# kcal and grams of protein per kg of body weight
case "$goal" in
    cut)      kcal_per_kg=27; prot_per_kg=2.2 ;;
    maintain) kcal_per_kg=33; prot_per_kg=1.8 ;;
    bulk)     kcal_per_kg=38; prot_per_kg=2.0 ;;
    *) echo "goal has to be cut, maintain, or bulk" >&2; exit 1 ;;
esac

read -r -p "Phone notification topic for ntfy.sh (optional, press Enter to skip): " topic

cals=$(awk "BEGIN { printf \"%d\", $kg * $kcal_per_kg + 0.5 }")
protein=$(awk "BEGIN { printf \"%.1f\", $kg * $prot_per_kg }")

mkdir -p "$DIR"
if [ -n "$topic" ]; then
cat > "$OUT" <<EOF
{
  "weight_kg": $kg,
  "goal": "$goal",
  "calorie_target": $cals,
  "protein_target": $protein,
  "ntfy_topic": "$topic"
}
EOF
else
cat > "$OUT" <<EOF
{
  "weight_kg": $kg,
  "goal": "$goal",
  "calorie_target": $cals,
  "protein_target": $protein
}
EOF
fi

echo "saved to $OUT"
cat "$OUT"

# --- external foods ---
# Each food is one line in the file, so we can read old ones back with grep.

lines=()

write_foods() {
    {
        echo '{'
        echo '  "foods": ['
        last=$(( ${#lines[@]} - 1 ))
        for i in "${!lines[@]}"; do
            sep=","
            [ "$i" -eq "$last" ] && sep=""
            echo "${lines[$i]}$sep"
        done
        echo '  ]'
        echo '}'
    } > "$FOOD_OUT"
}

echo ""
read -r -p "Log any external foods? (y/n): " ans

if [[ $ans =~ ^[Yy] ]]; then
    keep=n
    if [ -f "$FOOD_OUT" ]; then
        cat "$FOOD_OUT"
        read -r -p "Keep these? (y/n): " keep
    fi

    if [[ $keep =~ ^[Yy] ]]; then
        while IFS= read -r line; do
            lines+=("$line")
        done < <(grep '^    {' "$FOOD_OUT" | sed 's/,$//')
    fi

    while true; do
        read -r -p "Food name (blank to finish): " name
        [ -z "$name" ] && break

        read -r -p "Calories: " c
        [[ $c =~ $num ]] || { echo "calories must be a number" >&2; exit 1; }

        read -r -p "Protein in grams: " p
        [[ $p =~ $num ]] || { echo "protein must be a number" >&2; exit 1; }

        read -r -p "Quantity [1]: " q
        q=${q:-1}
        [[ $q =~ ^[1-9][0-9]*$ ]] || { echo "quantity must be a whole number" >&2; exit 1; }

        # escape backslashes and quotes so the JSON stays valid
        esc=${name//\\/\\\\}
        esc=${esc//\"/\\\"}
        c=$(awk "BEGIN { printf \"%d\", $c + 0.5 }")

        lines+=("    {\"name\": \"$esc\", \"calories\": $c, \"protein_g\": $p, \"quantity\": $q}")
    done

    write_foods
    echo "saved to $FOOD_OUT"
    cat "$FOOD_OUT"
fi

# the planner expects the file to exist
[ -f "$FOOD_OUT" ] || write_foods
