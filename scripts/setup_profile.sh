#!/usr/bin/env bash
# interactive setup wizard to configure body weight, training goal, and optional external foods

set -e

DIR="${XDG_CONFIG_HOME:-$HOME/.config}/dining-planner"
OUT="$DIR/profile.json"
FOOD_OUT="$DIR/external_food.json"
number_regex='^[0-9]+([.][0-9]+)?$'

read -r -p "Weight in kg: " weight_kg
[[ $weight_kg =~ $number_regex ]] || { echo "weight must be a number" >&2; exit 1; }

read -r -p "Goal (cut/maintain/bulk): " goal
goal=$(echo "$goal" | tr '[:upper:]' '[:lower:]')

# energy and protein multipliers per kg of body mass:
# cutting targets higher protein (2.2g/kg) to protect muscle during a deficit; bulking provides calorie surplus (38 kcal/kg)
case "$goal" in
    cut)      kcal_per_kg=27; prot_per_kg=2.2 ;;
    maintain) kcal_per_kg=33; prot_per_kg=1.8 ;;
    bulk)     kcal_per_kg=38; prot_per_kg=2.0 ;;
    *) echo "goal has to be cut, maintain, or bulk" >&2; exit 1 ;;
esac

read -r -p "Phone notification topic for ntfy.sh [boilerbulk_eroxyi]: " topic
topic=${topic:-boilerbulk_eroxyi}

calorie_target=$(awk "BEGIN { printf \"%d\", $weight_kg * $kcal_per_kg + 0.5 }")
protein_target=$(awk "BEGIN { printf \"%.1f\", $weight_kg * $prot_per_kg }")

mkdir -p "$DIR"
cat > "$OUT" <<EOF
{
  "weight_kg": $weight_kg,
  "goal": "$goal",
  "calorie_target": $calorie_target,
  "protein_target": $protein_target,
  "ntfy_topic": "$topic"
}
EOF

echo "saved to $OUT"
cat "$OUT"

# storing each food as an individual line in the array allows lightweight parsing with standard tools like grep and sed
food_lines=()

write_foods() {
    {
        echo '{'
        echo '  "foods": ['
        last_index=$(( ${#food_lines[@]} - 1 ))
        for idx in "${!food_lines[@]}"; do
            separator=","
            [ "$idx" -eq "$last_index" ] && separator=""
            echo "${food_lines[$idx]}$separator"
        done
        echo '  ]'
        echo '}'
    } > "$FOOD_OUT"
}

echo ""
read -r -p "Log any external foods? (y/n): " want_external_foods

if [[ $want_external_foods =~ ^[Yy] ]]; then
    keep_existing=n
    if [ -f "$FOOD_OUT" ]; then
        cat "$FOOD_OUT"
        read -r -p "Keep these? (y/n): " keep_existing
    fi

    if [[ $keep_existing =~ ^[Yy] ]]; then
        while IFS= read -r line; do
            food_lines+=("$line")
        done < <(grep '^    {' "$FOOD_OUT" | sed 's/,$//')
    fi

    while true; do
        read -r -p "Food name (blank to finish): " food_name
        [ -z "$food_name" ] && break

        read -r -p "Calories: " calories_input
        [[ $calories_input =~ $number_regex ]] || { echo "calories must be a number" >&2; exit 1; }

        read -r -p "Protein in grams: " protein_input
        [[ $protein_input =~ $number_regex ]] || { echo "protein must be a number" >&2; exit 1; }

        read -r -p "Quantity [1]: " quantity_input
        quantity_input=${quantity_input:-1}
        [[ $quantity_input =~ ^[1-9][0-9]*$ ]] || { echo "quantity must be a whole number" >&2; exit 1; }

        # escape backslashes and double quotes so custom food titles do not invalidate the json structure
        escaped_name=${food_name//\\/\\\\}
        escaped_name=${escaped_name//\"/\\\"}
        calories_input=$(awk "BEGIN { printf \"%d\", $calories_input + 0.5 }")

        food_lines+=("    {\"name\": \"$escaped_name\", \"calories\": $calories_input, \"protein_g\": $protein_input, \"quantity\": $quantity_input}")
    done

    write_foods
    echo "saved to $FOOD_OUT"
    cat "$FOOD_OUT"
fi

# initialize empty foods json if none exists so the planner has a consistent file to read
[ -f "$FOOD_OUT" ] || write_foods
