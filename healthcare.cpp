#include "openfhe.h" 

  

#include <chrono> 

#include <cmath> 

#include <cstdint> 

#include <filesystem> 

#include <fstream> 

#include <iomanip> 

#include <iostream> 

#include <numeric> 

#include <sstream> 

#include <stdexcept> 

#include <string> 

#include <vector> 

  

using namespace lbcrypto; 

using Clock = std::chrono::steady_clock; 

  

constexpr int NUM_TRIALS = 30; 

constexpr int PLAINTEXT_REPETITIONS = 1000; 

constexpr uint32_t BATCH_SIZE = 1024; 

constexpr uint64_t PLAINTEXT_MODULUS = 786433; 

  

struct TrialResult { 

    double plaintextMs; 

    double encodingMs; 

    double encryptionMs; 

    double homomorphicSumMs; 

    double decryptionMs; 

}; 

  

double elapsedMs(Clock::time_point start, Clock::time_point end) { 

    return std::chrono::duration<double, std::milli>( 

        end - start 

    ).count(); 

} 

  

// Calculate the mean of a collection of measurements. 

double mean(const std::vector<double>& values) { 

    double total = 0.0; 

  

    for (double value : values) { 

        total += value; 

    } 

  

    return total / values.size(); 

} 

  

// Calculate sample standard deviation. 

double standardDeviation(const std::vector<double>& values) { 

    if (values.size() < 2) { 

        return 0.0; 

    } 

  

    double average = mean(values); 

    double squaredDifferences = 0.0; 

  

    for (double value : values) { 

        double difference = value - average; 

        squaredDifferences += difference * difference; 

    } 

  

    return std::sqrt( 

        squaredDifferences / (values.size() - 1) 

    ); 

} 

  

// Read glucose measurements from the synthetic patient CSV. 

std::vector<int64_t> readGlucoseData(const std::string& filename) { 

    std::ifstream file(filename); 

  

    if (!file.is_open()) { 

        throw std::runtime_error("Could not open patient CSV."); 

    } 

  

    std::vector<int64_t> glucose; 

    std::string line; 

  

    // Skip CSV header. 

    std::getline(file, line); 

  

    while (std::getline(file, line)) { 

        std::stringstream stream(line); 

        std::string field; 

        std::vector<std::string> columns; 

  

        while (std::getline(stream, field, ',')) { 

            columns.push_back(field); 

        } 

  

        if (columns.size() < 3) { 

            throw std::runtime_error("Invalid CSV row."); 

        } 

  

        glucose.push_back(std::stoll(columns[2])); 

    } 

  

    if (glucose.empty()) { 

        throw std::runtime_error("No glucose measurements found."); 

    } 

  

    return glucose; 

} 

  

// Write all individual trial measurements. 

void saveTrials(const std::vector<TrialResult>& trials) { 

    std::ofstream file("results/trials.csv"); 

  

    if (!file.is_open()) { 

        throw std::runtime_error("Could not create trials.csv."); 

    } 

  

    file << "trial,plaintext_ms,encoding_ms,encryption_ms," 

            "homomorphic_sum_ms,decryption_ms,total_online_fhe_ms\n"; 

  

    file << std::fixed << std::setprecision(8); 

  

    for (size_t i = 0; i < trials.size(); i++) { 

        const auto& t = trials[i]; 

  

        double total = 

            t.encodingMs + 

            t.encryptionMs + 

            t.homomorphicSumMs + 

            t.decryptionMs; 

  

        file << i + 1 << "," 

             << t.plaintextMs << "," 

             << t.encodingMs << "," 

             << t.encryptionMs << "," 

             << t.homomorphicSumMs << "," 

             << t.decryptionMs << "," 

             << total << "\n"; 

    } 

} 

  

// Write summary statistics. 

void saveSummary( 

    double csvReadMs, 

    double contextGenerationMs, 

    double keyGenerationMs, 

    double sumKeyGenerationMs, 

    int64_t plaintextSum, 

    int64_t decryptedSum, 

    size_t patientCount, 

    const std::vector<TrialResult>& trials 

) { 

    std::vector<double> plaintextTimes; 

    std::vector<double> encodingTimes; 

    std::vector<double> encryptionTimes; 

    std::vector<double> sumTimes; 

    std::vector<double> decryptionTimes; 

    std::vector<double> totalTimes; 

  

    for (const auto& t : trials) { 

        plaintextTimes.push_back(t.plaintextMs); 

        encodingTimes.push_back(t.encodingMs); 

        encryptionTimes.push_back(t.encryptionMs); 

        sumTimes.push_back(t.homomorphicSumMs); 

        decryptionTimes.push_back(t.decryptionMs); 

  

        totalTimes.push_back( 

            t.encodingMs + 

            t.encryptionMs + 

            t.homomorphicSumMs + 

            t.decryptionMs 

        ); 

    } 

  

    std::ofstream file("results/performance.csv"); 

  

    if (!file.is_open()) { 

        throw std::runtime_error("Could not create performance.csv."); 

    } 

  

    file << "metric,mean,stddev,unit\n"; 

    file << std::fixed << std::setprecision(8); 

  

    // One-time measurements. 

    file << "patient_count," << patientCount << ",,records\n"; 

    file << "trial_count," << NUM_TRIALS << ",,trials\n"; 

    file << "csv_read," << csvReadMs << ",,ms\n"; 

    file << "context_generation," << contextGenerationMs << ",,ms\n"; 

    file << "key_generation," << keyGenerationMs << ",,ms\n"; 

    file << "evalsum_key_generation," << sumKeyGenerationMs << ",,ms\n"; 

  

    // Repeated measurements. 

    auto writeMetric = [&](const std::string& name, 

                           const std::vector<double>& values) { 

        file << name << "," 

             << mean(values) << "," 

             << standardDeviation(values) 

             << ",ms\n"; 

    }; 

  

    writeMetric("plaintext_computation", plaintextTimes); 

    writeMetric("plaintext_encoding", encodingTimes); 

    writeMetric("encryption", encryptionTimes); 

    writeMetric("homomorphic_sum", sumTimes); 

    writeMetric("decryption", decryptionTimes); 

    writeMetric("total_online_fhe", totalTimes); 

  

    // Total includes one-time setup plus average online processing. 

    double setupMs = 

        contextGenerationMs + 

        keyGenerationMs + 

        sumKeyGenerationMs; 

  

    file << "total_fhe_including_setup," 

         << setupMs + mean(totalTimes) 

         << ",," 

         << "ms\n"; 

  

    file << "plaintext_sum," << plaintextSum << ",,glucose_units\n"; 

    file << "decrypted_sum," << decryptedSum << ",,glucose_units\n"; 

  

    file << "exact_match," 

         << (plaintextSum == decryptedSum ? "true" : "false") 

         << ",,boolean\n"; 

} 

  

int main() { 

    try { 

        std::filesystem::create_directories("results"); 

  

        // ----------------------------------------------- 

        // 1. Read the dataset. 

        // ----------------------------------------------- 

  

        auto readStart = Clock::now(); 

  

        std::vector<int64_t> glucose = 

            readGlucoseData("data/patients.csv"); 

  

        auto readEnd = Clock::now(); 

  

        double csvReadMs = elapsedMs(readStart, readEnd); 

  

        std::cout << "Patient records loaded: " 

                  << glucose.size() << "\n"; 

  

        // ----------------------------------------------- 

        // 2. Calculate the plaintext reference sum. 

        // ----------------------------------------------- 

  

        int64_t plaintextSum = std::accumulate( 

            glucose.begin(), 

            glucose.end(), 

            int64_t{0} 

        ); 

  

        // ----------------------------------------------- 

        // 3. Configure OpenFHE. 

        // ----------------------------------------------- 

  

        CCParams<CryptoContextBFVRNS> parameters; 

  

        parameters.SetPlaintextModulus(PLAINTEXT_MODULUS); 

        parameters.SetBatchSize(BATCH_SIZE); 

        parameters.SetMultiplicativeDepth(1); 

  

        auto contextStart = Clock::now(); 

  

        CryptoContext<DCRTPoly> cryptoContext = 

            GenCryptoContext(parameters); 

  

        cryptoContext->Enable(PKE); 

        cryptoContext->Enable(KEYSWITCH); 

        cryptoContext->Enable(LEVELEDSHE); 

        cryptoContext->Enable(ADVANCEDSHE); 

  

        auto contextEnd = Clock::now(); 

  

        double contextGenerationMs = 

            elapsedMs(contextStart, contextEnd); 

  

        // ----------------------------------------------- 

        // 4. Generate keys once. 

        // ----------------------------------------------- 

  

        auto keyStart = Clock::now(); 

  

        auto keyPair = cryptoContext->KeyGen(); 

  

        if (!keyPair.good()) { 

            throw std::runtime_error("Key generation failed."); 

        } 

  

        auto keyEnd = Clock::now(); 

  

        double keyGenerationMs = 

            elapsedMs(keyStart, keyEnd); 

  

        auto sumKeyStart = Clock::now(); 

  

        cryptoContext->EvalSumKeyGen(keyPair.secretKey); 

  

        auto sumKeyEnd = Clock::now(); 

  

        double sumKeyGenerationMs = 

            elapsedMs(sumKeyStart, sumKeyEnd); 

  

        // ----------------------------------------------- 

        // 5. Warm-up trial. 

        // ----------------------------------------------- 

  

        Plaintext warmupPlaintext = 

            cryptoContext->MakePackedPlaintext(glucose); 

  

        auto warmupCiphertext = 

            cryptoContext->Encrypt( 

                keyPair.publicKey, 

                warmupPlaintext 

            ); 

  

        auto warmupSum = 

            cryptoContext->EvalSum(warmupCiphertext, BATCH_SIZE); 

  

        Plaintext warmupDecrypted; 

  

        cryptoContext->Decrypt( 

            keyPair.secretKey, 

            warmupSum, 

            &warmupDecrypted 

        ); 

  

        warmupDecrypted->SetLength(1); 

  

        if (warmupDecrypted->GetPackedValue().at(0) != plaintextSum) { 

            throw std::runtime_error("Warm-up result verification failed."); 

        } 

  

        std::cout << "\nWarm-up completed successfully.\n"; 

  

        // ----------------------------------------------- 

        // 6. Run 30 measured trials. 

        // ----------------------------------------------- 

  

        std::vector<TrialResult> trials; 

	int64_t verifiedDecryptedSum = 0; 

        std::cout << "\nRunning " 

                  << NUM_TRIALS 

                  << " benchmark trials...\n"; 

  

        for (int trial = 0; trial < NUM_TRIALS; trial++) { 

            TrialResult result{}; 

  

            // Plaintext benchmark. 

            // Repeat the sum 1,000 times to improve timing resolution. 

            volatile int64_t checksum = 0; 

  

            auto plainStart = Clock::now(); 

  

            for (int repetition = 0; 

                 repetition < PLAINTEXT_REPETITIONS; 

                 repetition++) { 

  

                int64_t sum = std::accumulate( 

                    glucose.begin(), 

                    glucose.end(), 

                    int64_t{0} 

                ); 

  

                checksum += sum; 

            } 

  

            auto plainEnd = Clock::now(); 

  

            if (checksum != 

                plaintextSum * PLAINTEXT_REPETITIONS) { 

                throw std::runtime_error( 

                    "Plaintext benchmark verification failed." 

                ); 

            } 

  

            result.plaintextMs = 

                elapsedMs(plainStart, plainEnd) / 

                PLAINTEXT_REPETITIONS; 

  

            // Encode glucose readings. 

            auto encodingStart = Clock::now(); 

  

            Plaintext plaintext = 

                cryptoContext->MakePackedPlaintext(glucose); 

  

            auto encodingEnd = Clock::now(); 

  

            result.encodingMs = 

                elapsedMs(encodingStart, encodingEnd); 

  

            // Encrypt. 

            auto encryptionStart = Clock::now(); 

  

            auto encryptedData = 

                cryptoContext->Encrypt( 

                    keyPair.publicKey, 

                    plaintext 

                ); 

  

            auto encryptionEnd = Clock::now(); 

  

            result.encryptionMs = 

                elapsedMs(encryptionStart, encryptionEnd); 

  

            // Homomorphic summation. 

            auto sumStart = Clock::now(); 

  

            auto encryptedSum = 

                cryptoContext->EvalSum( 

                    encryptedData, 

                    BATCH_SIZE 

                ); 

  

            auto sumEnd = Clock::now(); 

  

            result.homomorphicSumMs = 

                elapsedMs(sumStart, sumEnd); 

  

            // Decrypt. 

            Plaintext decrypted; 

  

            auto decryptStart = Clock::now(); 

  

            cryptoContext->Decrypt( 

                keyPair.secretKey, 

                encryptedSum, 

                &decrypted 

            ); 

  

            auto decryptEnd = Clock::now(); 

  

            result.decryptionMs = 

                elapsedMs(decryptStart, decryptEnd); 

  

            decrypted->SetLength(1); 

  

            int64_t decryptedSum = 

                decrypted->GetPackedValue().at(0); 

	verifiedDecryptedSum = decryptedSum; 

            if (decryptedSum != plaintextSum) { 

                throw std::runtime_error( 

                    "FHE verification failed during trial " + 

                    std::to_string(trial + 1) 

                ); 

            } 

  

            trials.push_back(result); 

  

            std::cout << "Trial " 

                      << trial + 1 

                      << "/" << NUM_TRIALS 

                      << " completed. Verification: PASS\n"; 

        } 

  

        // ----------------------------------------------- 

        // 7. Save results. 

        // ----------------------------------------------- 

  

        saveTrials(trials); 

  

        saveSummary( 

    csvReadMs, 

    contextGenerationMs, 

    keyGenerationMs, 

    sumKeyGenerationMs, 

    plaintextSum, 

    verifiedDecryptedSum, 

    glucose.size(), 

    trials 

); 

  

        // ----------------------------------------------- 

        // 8. Display summary. 

        // ----------------------------------------------- 

  

        std::vector<double> encryptionTimes; 

        std::vector<double> sumTimes; 

        std::vector<double> decryptionTimes; 

        std::vector<double> totalTimes; 

  

        for (const auto& t : trials) { 

            encryptionTimes.push_back(t.encryptionMs); 

            sumTimes.push_back(t.homomorphicSumMs); 

            decryptionTimes.push_back(t.decryptionMs); 

  

            totalTimes.push_back( 

                t.encodingMs + 

                t.encryptionMs + 

                t.homomorphicSumMs + 

                t.decryptionMs 

            ); 

        } 

  

        std::cout << "\n========== BENCHMARK RESULTS ==========\n"; 

  

        std::cout << "Patients: " << glucose.size() << "\n"; 

        std::cout << "Trials: " << NUM_TRIALS << "\n"; 

        std::cout << "Plaintext sum: " << plaintextSum << "\n"; 

        std::cout << "All decrypted results matched: YES\n"; 

  

        std::cout << std::fixed << std::setprecision(6); 

  

        std::cout << "\nOne-time setup:\n"; 

        std::cout << "Context generation: " 

                  << contextGenerationMs << " ms\n"; 

        std::cout << "Key generation: " 

                  << keyGenerationMs << " ms\n"; 

        std::cout << "EvalSum key generation: " 

                  << sumKeyGenerationMs << " ms\n"; 

  

        std::cout << "\nRepeated operation averages:\n"; 

  

        std::cout << "Encryption: " 

                  << mean(encryptionTimes) << " ms" 

                  << " (SD: " << standardDeviation(encryptionTimes) 

                  << " ms)\n"; 

  

        std::cout << "Homomorphic sum: " 

                  << mean(sumTimes) << " ms" 

                  << " (SD: " << standardDeviation(sumTimes) 

                  << " ms)\n"; 

  

        std::cout << "Decryption: " 

                  << mean(decryptionTimes) << " ms" 

                  << " (SD: " << standardDeviation(decryptionTimes) 

                  << " ms)\n"; 

  

        std::cout << "Total online FHE: " 

                  << mean(totalTimes) << " ms" 

                  << " (SD: " << standardDeviation(totalTimes) 

                  << " ms)\n"; 

  

        std::cout << "\nFiles saved:\n"; 

        std::cout << "results/trials.csv\n"; 

        std::cout << "results/performance.csv\n"; 

  

        return 0; 

    } 

    catch (const std::exception& error) { 

        std::cerr << "\nERROR: " << error.what() << "\n"; 

        return 1; 

    } 

} 