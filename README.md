# CKKS Logistic Regression and Key Recovery Attack

This project implements logistic regression inference on encrypted data using the CKKS homomorphic encryption scheme in OpenFHE and investigates the effectiveness of a secret-key recovery attack under different parameter configurations.

Using the Wisconsin Diagnostic Breast Cancer dataset, the project compares plaintext and encrypted inference results and evaluates secret-key recovery across different scaling modulus sizes and input magnitudes.

---

## 1. Prerequisites

- macOS or Linux (Windows users can use WSL)
- Git
- A C++17-compatible compiler
- CMake 3.16 or newer
- OpenFHE v1.6.1

The dataset and pre-trained model files are included in this repository. Python is not required to run the CKKS inference and key recovery experiments.

### macOS

Install the required development tools:

```bash
xcode-select --install
brew install cmake git
```

### Ubuntu / Debian

```bash
sudo apt update
sudo apt install build-essential cmake git
```

---

## 2. Installing OpenFHE

> [!NOTE]
> This installation is only required once. If you already have OpenFHE v1.6.1 installed, skip this section and specify your existing installation path when building the project.

OpenFHE must be installed before building this project. The experiments were conducted using OpenFHE v1.6.1 with OpenMP disabled.

Run the following commands to download, build, and install OpenFHE:

```bash
cd "$HOME"

git clone --branch v1.6.1 --depth 1 \
    https://github.com/openfheorg/openfhe-development.git

cd openfhe-development

cmake -S . -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$HOME/.local/openfhe" \
    -DWITH_OPENMP=OFF \
    -DBUILD_UNITTESTS=OFF \
    -DBUILD_EXAMPLES=OFF \
    -DBUILD_BENCHMARKS=OFF

cmake --build build --parallel 4
cmake --install build
```

OpenFHE will be installed in:

```text
$HOME/.local/openfhe
```

For more information, see the [official OpenFHE repository](https://github.com/openfheorg/openfhe-development).

---

## 3. Clone the Repository

Clone this repository into any directory of your choice:

```bash
git clone https://github.com/<username>/ckks-key-recovery.git
cd ckks-key-recovery
```

All commands in the following sections should be executed from the repository root.

### Repository Structure

```text
ckks-key-recovery/
├── README.md
├── plaintextLR.py
├── run_experiments.sh
├── data/
│   ├── wdbc.data
│   └── wdbc.names
└── ckks/
    ├── CMakeLists.txt
    ├── ckks_lr.cpp
    └── reference/
        ├── model.csv
        ├── scaler.csv
        ├── train.csv
        ├── test.csv
        └── test_predictions.csv
```

- `plaintextLR.py`: Plaintext logistic regression implementation.
- `run_experiments.sh`: Script for running the full set of experiments.
- `data/`: Wisconsin Diagnostic Breast Cancer dataset.
- `ckks/ckks_lr.cpp`: CKKS-based logistic regression inference and secret-key recovery implementation.
- `ckks/reference/`: Pre-trained model parameters, feature scaling parameters, dataset splits, and reference predictions.

The build and experiment output directories are generated locally.

---

## 4. Build the Project

From the repository root, run:

```bash
cmake -S ckks -B ckks/build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$HOME/.local/openfhe"

cmake --build ckks/build --parallel 4
```

If OpenFHE is installed in a different location, replace `$HOME/.local/openfhe` with the corresponding installation path.

The compiled executable will be located at:

```text
ckks/build/ckks_lr
```

The project must be built in `ckks/build/` because the experiment script uses this location.

This step is required only once unless the source code or build configuration changes.

---

## 5. Run a Single Experiment

Before running the full set of experiments, verify the installation by executing:

```bash
./ckks/build/ckks_lr data/wdbc.data ckks/reference 40 8
```

The arguments are:

| Argument         | Description                              |
| ---------------- | ---------------------------------------- |
| `data/wdbc.data` | Path to the dataset                      |
| `ckks/reference` | Directory containing the reference files |
| `40`             | Scaling modulus size in bits             |
| `8`              | Input multiplier                         |

The program prints a comma-separated result containing inference accuracy, numerical error, and secret-key recovery results.

Since the cryptographic operations involve randomness, numerical errors and recovery outcomes may vary between runs.

---

## 6. Run All Experiments

From the repository root, run:

```bash
bash run_experiments.sh
```

The script evaluates the following parameter configurations:

| Parameter                   | Values             |
| --------------------------- | ------------------ |
| Scaling modulus size (bits) | 30, 40, 50         |
| Input multiplier            | 1, 8, 32, 128, 512 |
| Trials per configuration    | 100                |
| Total configurations        | 15                 |
| Total trials                | 1,500              |

The output files are generated in:

```text
ckks/experiments/
├── results.csv
└── stderr.log
```

The full experiment may take a considerable amount of time depending on the hardware.

---

## 7. Results

The experimental results are saved in `ckks/experiments/results.csv`. Each row corresponds to one trial.

| Column               | Description                                                                                |
| -------------------- | ------------------------------------------------------------------------------------------ |
| `scaling_mod_size`   | Scaling modulus size in bits                                                               |
| `input_multiplier`   | Multiplicative scaling factor applied to the input data                                    |
| `trial`              | Trial number within the parameter configuration                                            |
| `status`             | Execution status: `OK`, `RECOVERY_ERROR`, `ERROR`, or `CRASH`                              |
| `plain_accuracy`     | Classification accuracy of plaintext inference (%)                                         |
| `ckks_accuracy`      | Classification accuracy of encrypted inference (%)                                         |
| `disagreements`      | Number of differing predictions between plaintext and CKKS inference                       |
| `max_logit_error`    | Maximum absolute difference between plaintext and CKKS logits                              |
| `poly_match`         | Whether the internal decryption polynomial was reconstructed exactly                       |
| `encoding_error_inf` | Infinity norm of the encoding error                                                        |
| `key_match`          | Whether the secret key was successfully recovered; `NA` if recovery could not be attempted |
| `error`              | Error message, if applicable                                                               |

Additional diagnostic messages are recorded in `ckks/experiments/stderr.log`.

---

## Quick Start

Once OpenFHE and CMake are installed:

```bash
git clone https://github.com/<username>/ckks-key-recovery.git
cd ckks-key-recovery

cmake -S ckks -B ckks/build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$HOME/.local/openfhe"

cmake --build ckks/build --parallel 4

# Run a single experiment
./ckks/build/ckks_lr data/wdbc.data ckks/reference 40 8

# Run all experiments
bash run_experiments.sh
```

Results are saved in `ckks/experiments/results.csv`.

---

## Dataset

This project uses the [Wisconsin Diagnostic Breast Cancer dataset](https://archive.ics.uci.edu/dataset/17/breast+cancer+wisconsin+diagnostic) from the UCI Machine Learning Repository.

## Disclaimer

This project was developed for academic research and educational purposes as part of CSE 208 (Advanced Cryptography) at the University of California, San Diego.
