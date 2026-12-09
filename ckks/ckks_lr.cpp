#include "openfhe.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace lbcrypto;
using namespace std;
namespace fs = filesystem;

using Csv = vector<vector<string>>;

constexpr int kFeatures = 30;
constexpr int kRows = 128;
constexpr int kSlots = 8192;

Csv read_csv(const fs::path &path, bool header, size_t columns)
{
    ifstream input(path);

    string line;
    if (header)
    {
        getline(input, line);
    }

    Csv rows;
    while (getline(input, line))
    {
        istringstream row(line);
        vector<string> fields;
        for (string field; getline(row, field, ',');)
        {
            fields.push_back(field);
        }
        rows.push_back(fields);
    }

    return rows;
}

string csv_escape(const std::string &value)
{
    std::string result = "\"";

    for (char c : value)
    {
        if (c == '"')
        {
            result += "\"\"";
        }
        else if (c == '\n' || c == '\r')
        {
            result += ' ';
        }
        else
        {
            result += c;
        }
    }

    return result + "\"";
}

int main(int argc, char **argv)
{
    if (argc != 5)
    {
        cerr << "invalid argument number\n";
        return 1;
    }

    try
    {
        const fs::path ref = argv[2];
        const int scalingModSize = std::stoi(argv[3]);
        const double inputMultiplier = std::stod(argv[4]);
        const auto raw = read_csv(argv[1], false, 32);
        const auto scaler = read_csv(ref / "scaler.csv", true, 3);
        const auto model = read_csv(ref / "model.csv", true, 31);
        const auto expected = read_csv(ref / "test_predictions.csv", true, 5);

        vector<size_t> testRows;
        vector<int> labels;
        double intercept = stod(model[0][kFeatures]);

        for (const auto &test : expected)
        {
            const size_t index = stoul(test[0]);
            const auto &sample = raw.at(index);
            int label = sample[1] == "M" ? 1 : 0;

            testRows.push_back(index);
            labels.push_back(label);
        }

        vector<double> features(kSlots, 0.0);
        vector<double> weights(kSlots, 0.0);
        vector<double> plainLogits(expected.size(), intercept);

        for (int i = 0; i < kFeatures; i++)
        {
            const double mean = stod(scaler[i][1]);
            const double scale = stod(scaler[i][2]);
            const double weight = stod(model[0][i]);
            for (size_t j = 0; j < expected.size(); j++)
            {
                const auto &sample = raw[testRows[j]];
                const size_t slot = i * kRows + j;
                features[slot] = inputMultiplier * (stod(sample[i + 2]) - mean) / scale;
                weights[slot] = weight;
                plainLogits[j] += weight * features[slot];
            }
        }

        CCParams<CryptoContextCKKSRNS> params;
        params.SetSecurityLevel(HEStd_128_classic);
        params.SetRingDim(16384);
        params.SetBatchSize(kSlots);
        params.SetMultiplicativeDepth(1);
        params.SetScalingModSize(scalingModSize);
        // params.SetFirstModSize(40);
        params.SetCKKSDataType(COMPLEX);
        auto cc = GenCryptoContext(params);
        cc->Enable(PKE);
        cc->Enable(KEYSWITCH);
        cc->Enable(LEVELEDSHE);

        const auto keys = cc->KeyGen();
        const vector<int> rotations = {128, 256, 512, 1024, 2048};

        cc->EvalRotateKeyGen(keys.secretKey, rotations);

        const auto encryptedFeatures = cc->Encrypt(keys.publicKey, cc->MakeCKKSPackedPlaintext(features));

        const auto encodedWeights = cc->MakeCKKSPackedPlaintext(weights);

        auto encryptedLogits = cc->EvalMult(encryptedFeatures, encodedWeights);

        for (const int32_t rotate : rotations)
        {
            const auto rotated = cc->EvalRotate(encryptedLogits, rotate);
            encryptedLogits = cc->EvalAdd(encryptedLogits, rotated);
        }
        encryptedLogits = cc->EvalAdd(encryptedLogits, intercept);

        encryptedLogits = cc->Compress(encryptedLogits, 1, 1);

        Plaintext decoded;
        cc->Decrypt(keys.secretKey, encryptedLogits, &decoded);

        decoded->SetLength(kSlots);

        const auto logits = decoded->GetRealPackedValue();

        size_t plainCorrect = 0;
        size_t ckksCorrect = 0;
        size_t disagreements = 0;
        double maxError = 0.0;

        for (size_t i = 0; i < expected.size(); ++i)
        {
            const int plainPrediction = plainLogits[i] >= 0.0;
            const int ckksPrediction = logits[i] >= 0.0;

            plainCorrect += plainPrediction == labels[i];
            ckksCorrect += ckksPrediction == labels[i];

            disagreements += plainPrediction != ckksPrediction;

            maxError = std::max(
                maxError,
                std::abs(logits[i] - plainLogits[i]));
        }

        const double plainAccuracy =
            100.0 * plainCorrect / expected.size();

        const double ckksAccuracy =
            100.0 * ckksCorrect / expected.size();

        // secret key recovery
        Plaintext reencoded = cc->MakeCKKSPackedPlaintext(
            decoded->GetCKKSPackedValue(),
            encryptedLogits->GetNoiseScaleDeg(),
            encryptedLogits->GetLevel());

        DCRTPoly reencodedPoly = reencoded->GetElement<DCRTPoly>();
        reencodedPoly.SetFormat(Format::EVALUATION);

        DCRTPoly c0 = encryptedLogits->GetElements()[0];
        DCRTPoly c1 = encryptedLogits->GetElements()[1];
        DCRTPoly secret = keys.secretKey->GetPrivateElement();

        secret.DropLastElements(secret.GetNumOfElements() - c1.GetNumOfElements());

        c0.SetFormat(Format::EVALUATION);
        c1.SetFormat(Format::EVALUATION);
        secret.SetFormat(Format::EVALUATION);

        DCRTPoly decryptedPoly = c0 + c1 * secret;
        bool polynomialMatch = decryptedPoly == reencodedPoly;

        // Measure the coefficient infinity norm of
        // epsilon = Encode(Decode(m')) - m'.

        auto encodingErrorPoly =
            reencodedPoly - decryptedPoly;

        encodingErrorPoly.SetFormat(Format::COEFFICIENT);

        const auto &errorTower =
            encodingErrorPoly.GetElementAtIndex(0);

        const uint64_t q =
            errorTower.GetModulus().ConvertToInt();

        const auto &coefficients = errorTower.GetValues();

        uint64_t encodingErrorInf = 0;

        for (size_t i = 0; i < coefficients.GetLength(); ++i)
        {
            const uint64_t residue =
                coefficients[i].ConvertToInt();

            const uint64_t absoluteError =
                (residue <= q / 2)
                    ? residue
                    : q - residue;

            encodingErrorInf =
                std::max(encodingErrorInf, absoluteError);
        }

        bool keyMatch = false;
        string recoveryError;

        try
        {
            const auto recoveredKey =
                c1.MultiplicativeInverse() * (reencodedPoly - c0);

            keyMatch = recoveredKey == secret;
        }
        catch (const exception &e)
        {
            recoveryError = e.what();
        }

        cout << setprecision(17);

        cout
            << (recoveryError.empty() ? "OK" : "RECOVERY_ERROR")
            << ',' << plainAccuracy
            << ',' << ckksAccuracy
            << ',' << disagreements
            << ',' << maxError
            << ',' << (polynomialMatch ? 1 : 0)
            << ',' << encodingErrorInf
            << ',';

        if (recoveryError.empty())
        {
            cout << (keyMatch ? "1" : "0");
        }
        else
        {
            cout << "NA";
        }

        cout << ','
             << csv_escape(recoveryError)
             << '\n';
    }
    catch (const exception &error)
    {
        cout
            << "ERROR,NA,NA,NA,NA,NA,NA,NA,"
            << csv_escape(error.what())
            << '\n';

        return 0;
    }
}