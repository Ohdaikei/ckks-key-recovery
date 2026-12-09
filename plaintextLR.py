"""Train a plaintext logistic regression baseline on UCI WDBC (DOI 10.24432/C5DW2B).

Dependencies: numpy, scikit-learn, and matplotlib for plots.
Run with --help for data, plot, and CSV export options.
"""

import argparse
import csv
from pathlib import Path

import numpy as np
from sklearn.datasets import load_breast_cancer
from sklearn.metrics import accuracy_score, roc_auc_score
from sklearn.model_selection import train_test_split

SEED = 42
TEST_FRACTION = 0.20
LEARNING_RATE = 0.1
STEPS = 5_000
THRESHOLD = 0.5


def load_data(path):
    dataset = load_breast_cancer()
    feature_names = [name.replace(" ", "_") for name in dataset.feature_names]
    if path is None:
        labels = dataset.target_names[dataset.target] == "malignant"
        return dataset.data, labels.astype(np.int64), feature_names

    features, labels = [], []
    with path.open(encoding="utf-8", newline="") as file:
        for line_number, row in enumerate(csv.reader(file), start=1):
            if not row:
                continue
            if len(row) != len(feature_names) + 2 or row[1] not in ("B", "M"):
                raise ValueError(f"Line {line_number}: expected ID, B/M, and 30 features")
            try:
                values = [float(value) for value in row[2:]]
            except ValueError as error:
                raise ValueError(f"Line {line_number}: expected numeric features") from error
            features.append(values)
            labels.append(int(row[1] == "M"))

    features = np.asarray(features, dtype=np.float64)
    if not len(features) or not np.isfinite(features).all():
        raise ValueError("Expected a nonempty dataset with finite features")
    return features, np.array(labels, dtype=np.int64), feature_names


def sigmoid(logits):
    return np.exp(-np.logaddexp(0.0, -logits))


def log_loss(logits, labels):
    return np.logaddexp(0.0, (1 - 2 * labels) * logits).mean()


def fit(features, labels):
    n_samples, n_features = features.shape
    weights = np.zeros(n_features)
    intercept = 0.0
    losses = np.empty(STEPS + 1)

    for step in range(STEPS):
        logits = features @ weights + intercept
        losses[step] = log_loss(logits, labels)
        residuals = sigmoid(logits) - labels
        weights -= LEARNING_RATE * (features.T @ residuals / n_samples)
        intercept -= LEARNING_RATE * residuals.mean()

    losses[-1] = log_loss(features @ weights + intercept, labels)
    return weights, intercept, losses


def plot_results(losses, labels, probabilities, predictions, path, show):
    import matplotlib.pyplot as plt
    from sklearn.metrics import ConfusionMatrixDisplay, RocCurveDisplay

    fig, axes = plt.subplots(1, 3, figsize=(13, 4), layout="constrained")
    axes[0].plot(np.arange(len(losses)), losses)
    axes[0].set(title="Training log loss", xlabel="Gradient updates", ylabel="Mean log loss")

    RocCurveDisplay.from_predictions(labels, probabilities, ax=axes[1])
    axes[1].plot([0, 1], [0, 1], "--", color="0.6", linewidth=1)
    axes[1].set_title("Test ROC curve")

    ConfusionMatrixDisplay.from_predictions(
        labels, predictions, labels=[0, 1], display_labels=["Benign", "Malignant"],
        colorbar=False, cmap="Blues", ax=axes[2],
    )
    axes[2].set_title(f"Test confusion matrix at {THRESHOLD:g}")

    if path is not None:
        fig.savefig(path, dpi=150)
    if show:
        plt.show()
    plt.close(fig)


def write_csv(directory, name, header, rows):
    with (directory / name).open("w", encoding="utf-8", newline="") as file:
        writer = csv.writer(file)
        writer.writerow(header)
        writer.writerows(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--data", type=Path, help="Path to UCI wdbc.data (default: bundled copy)")
    parser.add_argument("--export-dir", type=Path, help="Write reference CSV files here")
    parser.add_argument("--plot", type=Path, help="Save the figures to this file")
    parser.add_argument("--no-show", action="store_true", help="Skip opening the figure window")
    args = parser.parse_args()

    try:
        features, labels, feature_names = load_data(args.data)
        train_idx, test_idx = train_test_split(
            np.arange(len(labels)), test_size=TEST_FRACTION, random_state=SEED, stratify=labels,
        )
    except (OSError, ValueError) as error:
        parser.error(str(error))

    train_raw = features[train_idx]
    train_mean = train_raw.mean(axis=0)
    train_std = train_raw.std(axis=0)
    train_scale = np.where(train_std == 0.0, 1.0, train_std)
    X_train = (train_raw - train_mean) / train_scale
    X_test = (features[test_idx] - train_mean) / train_scale
    y_train, y_test = labels[train_idx], labels[test_idx]

    weights, intercept, losses = fit(X_train, y_train)
    logits = X_test @ weights + intercept
    probabilities = sigmoid(logits)
    predictions = (probabilities >= THRESHOLD).astype(np.int64)

    print(f"Train: {len(y_train)} rows | Test: {len(y_test)} rows | Seed: {SEED}")
    print(f"Training log loss: {losses[0]:.6f} -> {losses[-1]:.6f}")
    print(f"Test accuracy: {accuracy_score(y_test, predictions):.4%}")
    print(f"Test ROC AUC:  {roc_auc_score(y_test, probabilities):.6f}")
    print(f"Test log loss: {log_loss(logits, y_test):.6f}")

    if args.export_dir is not None:
        directory = args.export_dir
        directory.mkdir(parents=True, exist_ok=True)
        for split, matrix, targets in (("train", X_train, y_train), ("test", X_test, y_test)):
            write_csv(
                directory, f"{split}.csv", [*feature_names, "label"],
                ((*row, target) for row, target in zip(matrix, targets)),
            )
        write_csv(
            directory, "scaler.csv", ["feature", "mean", "scale"],
            zip(feature_names, train_mean, train_scale),
        )
        write_csv(directory, "model.csv", [*feature_names, "intercept"], [(*weights, intercept)])
        write_csv(
            directory, "test_predictions.csv",
            ["source_row", "label", "logit", "p_malignant", "prediction"],
            zip(test_idx, y_test, logits, probabilities, predictions),
        )
        print(f"CSV files written to {directory.resolve()}")

    if args.plot is not None or not args.no_show:
        plot_results(losses, y_test, probabilities, predictions, args.plot, not args.no_show)


if __name__ == "__main__":
    main()
