
#!/usr/bin/env bash

set -uo pipefail

# Run from the repository root.
cd "$(dirname "${BASH_SOURCE[0]}")" || exit 1
BINARY="./ckks/build/ckks_lr"
DATA="data/wdbc.data"
REFERENCE="ckks/reference"

OUTPUT_DIR="ckks/experiments"
RESULTS="${OUTPUT_DIR}/results.csv"
STDERR_LOG="${OUTPUT_DIR}/stderr.log"

SCALING_MOD_SIZES=(30 40 50)
INPUT_MULTIPLIERS=(1 8 32 128 512)
TRIALS=100

mkdir -p "$OUTPUT_DIR"

# Build the C++ application before the experiments.
cmake --build ckks/build || exit 1

if [[ ! -x "$BINARY" ]]; then
    echo "Executable not found: $BINARY" >&2
    exit 1
fi

if [[ ! -f "$DATA" ]]; then
    echo "Dataset not found: $DATA" >&2
    exit 1
fi

# Overwrite results from any previous run.
printf '%s\n' \
  'scaling_mod_size,input_multiplier,trial,status,plain_accuracy,ckks_accuracy,disagreements,max_logit_error,poly_match,encoding_error_inf,key_match,error' \
  > "$RESULTS"

: > "$STDERR_LOG"

completed=0
total=$(( ${#SCALING_MOD_SIZES[@]} * ${#INPUT_MULTIPLIERS[@]} * TRIALS ))

for scaling in "${SCALING_MOD_SIZES[@]}"; do
    for multiplier in "${INPUT_MULTIPLIERS[@]}"; do
        for ((trial=1; trial<=TRIALS; trial++)); do

            completed=$((completed + 1))

            echo "[$completed/$total] scaling=$scaling alpha=$multiplier trial=$trial"

            # Each execution starts a fresh process.
            # The C++ program generates new keys and ciphertexts.
            row=$("$BINARY" \
                "$DATA" \
                "$REFERENCE" \
                "$scaling" \
                "$multiplier" \
                2>>"$STDERR_LOG")
            exit_code=$?

            if [[ $exit_code -ne 0 || -z "$row" ]]; then
                # Unexpected process-level failure.
                row='CRASH,NA,NA,NA,NA,NA,NA,NA,"Process failed"'
            fi

            printf '%s,%s,%s,%s\n' \
                "$scaling" \
                "$multiplier" \
                "$trial" \
                "$row" \
                >> "$RESULTS"

        done
    done
done

echo
echo "Experiments finished."
echo "Results: $RESULTS"
echo "Stderr log: $STDERR_LOG"
