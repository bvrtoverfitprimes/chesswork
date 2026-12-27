#define TRAINING
#include "../engine/engine.cpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <functional>
#include <numbers>
#include <random>

constexpr int width = Polisher::width, hidden = Polisher::hidden, hintCount = Polisher::hintCount, buckets = Polisher::buckets;
constexpr int inputs = 2 * width + hintCount, batchSize = 16384, warmup = 200;
constexpr float scale = 400, hintScale = 200, scoreTrust = 0.65f, leak = 0.01f, decay = 0.01f, peak = 0.001f;
constexpr float slope = std::numbers::ln10_v<float> / 400;

void observe(const Board&) {}

float chanceOf(float score) { return 1 / (1 + std::exp(-slope * score)); }

struct Sample {
    std::uint8_t squares[32], pieces[32], count = 0, view = 0;
    std::int16_t core = 0, hints[hintCount];
    float score = 0, target = 0;
};

enum Layer { Features, Start, Dense, Bias, Outer, OuterBias, LayerCount };

struct Network {
    std::array<std::vector<float>, LayerCount> layers;

    Network() {
        const std::size_t sizes[] = {768 * width, width, inputs * hidden, hidden, hidden * buckets, buckets};
        for (int layer = 0; layer < LayerCount; ++layer) layers[layer].assign(sizes[layer], 0);
    }

    void clear() {
        for (auto& layer : layers) std::fill(layer.begin(), layer.end(), 0.f);
    }
};

struct Pass {
    float sums[2 * width], lit[inputs], deep[hidden], shaped[hidden], slopes[inputs];
    int seats[2][32];
};

bool read(const std::string& line, Sample& sample) {
    const std::size_t first = line.find(" | "), last = line.rfind(" | ");
    if (first == last) return false;
    const Board board(line.substr(0, first));
    if (std::popcount(board.occupied()) <= netMen || board.halfmoves > 40) return false;
    Evaluation evaluation(board);
    evaluation.run();
    if (evaluation.lone || (!evaluation.hints[9] && !evaluation.hints[10])) return false;
    const Color us = board.turn;
    const int flips[] = {(us == White ? 0 : 56) ^ (board.king(us) % 8 > 3 ? 7 : 0), (us == White ? 56 : 0) ^ (board.king(!us) % 8 > 3 ? 7 : 0)};
    sample = {};
    for (Bitboard men = board.occupied(); men;) {
        const int square = popLowest(men);
        const bool enemy = !(board.colors[us] & bit(square));
        sample.squares[sample.count] = std::uint8_t(square);
        sample.pieces[sample.count++] = std::uint8_t(board.squares[square] + 6 * enemy);
    }
    sample.view = std::uint8_t(flips[0] | (flips[1] & 7 ? 64 : 0));
    sample.core = std::int16_t(std::clamp(evaluation.core, -30000, 30000));
    for (int i = 0; i < hintCount; ++i) sample.hints[i] = std::int16_t(std::lround(evaluation.hints[i] * hintScale));
    const float score = std::stof(line.substr(first + 3)), result = std::stof(line.substr(last + 3));
    sample.score = us == White ? score : -score;
    sample.target = scoreTrust * chanceOf(sample.score) + (1 - scoreTrust) * (us == White ? result : 1 - result);
    return true;
}

int bucketOf(const Sample& sample) { return std::min((sample.count - 1) / 4, buckets - 1); }

float forward(const Network& net, const Sample& sample, Pass& pass) {
    const int mine = sample.view & 63, theirs = (mine & 56 ? 0 : 56) ^ (sample.view & 64 ? 7 : 0);
    for (int side : {0, 1}) {
        float* sums = pass.sums + side * width;
        std::copy(net.layers[Start].begin(), net.layers[Start].end(), sums);
        for (int i = 0; i < sample.count; ++i) {
            const int piece = side ? (sample.pieces[i] + 6) % 12 : sample.pieces[i];
            pass.seats[side][i] = (piece * 64 + (sample.squares[i] ^ (side ? theirs : mine))) * width;
            const float* row = &net.layers[Features][pass.seats[side][i]];
            for (int k = 0; k < width; ++k) sums[k] += row[k];
        }
    }
    for (int k = 0; k < 2 * width; ++k) {
        const float value = std::min(std::max(pass.sums[k], 0.f), 1.f);
        pass.lit[k] = value * value;
    }
    for (int k = 0; k < hintCount; ++k) pass.lit[2 * width + k] = sample.hints[k] / hintScale;
    const int bucket = bucketOf(sample);
    float total = net.layers[OuterBias][bucket];
    for (int row = 0; row < hidden; ++row) {
        const float* weights = &net.layers[Dense][row * inputs];
        float sum = net.layers[Bias][row];
        for (int k = 0; k < inputs; ++k) sum += weights[k] * pass.lit[k];
        pass.deep[row] = sum;
        pass.shaped[row] = std::min(std::max(sum, 0.f), 1.f) + leak * sum;
        total += pass.shaped[row] * net.layers[Outer][bucket * hidden + row];
    }
    return total * scale;
}

void backward(const Network& net, const Sample& sample, Pass& pass, float slopeOut, Network& slopes) {
    slopeOut *= scale;
    const int bucket = bucketOf(sample);
    slopes.layers[OuterBias][bucket] += slopeOut;
    std::fill_n(pass.slopes, inputs, 0.f);
    for (int row = 0; row < hidden; ++row) {
        slopes.layers[Outer][bucket * hidden + row] += slopeOut * pass.shaped[row];
        const bool open = pass.deep[row] > 0 && pass.deep[row] < 1;
        const float share = slopeOut * net.layers[Outer][bucket * hidden + row] * (open + leak);
        slopes.layers[Bias][row] += share;
        const float* weights = &net.layers[Dense][row * inputs];
        float* change = &slopes.layers[Dense][row * inputs];
        for (int k = 0; k < inputs; ++k) {
            change[k] += share * pass.lit[k];
            pass.slopes[k] += share * weights[k];
        }
    }
    for (int side : {0, 1}) {
        float* back = pass.slopes + side * width;
        const float* sums = pass.sums + side * width;
        for (int k = 0; k < width; ++k) back[k] = sums[k] > 0 && sums[k] < 1 ? back[k] * 2 * sums[k] : 0;
        for (int k = 0; k < width; ++k) slopes.layers[Start][k] += back[k];
        for (int i = 0; i < sample.count; ++i) {
            float* change = &slopes.layers[Features][pass.seats[side][i]];
            for (int k = 0; k < width; ++k) change[k] += back[k];
        }
    }
}

void together(int threads, const std::function<void(int)>& work) {
    std::vector<std::thread> team;
    for (int i = 0; i < threads; ++i) team.emplace_back(work, i);
    for (std::thread& member : team) member.join();
}

double errorOf(const Network& net, const std::vector<Sample>& samples, int threads) {
    std::vector<double> sums(threads);
    together(threads, [&](int thread) {
        Pass pass;
        double sum = 0;
        for (std::size_t i = thread; i < samples.size(); i += threads) {
            const double miss = chanceOf(samples[i].core + forward(net, samples[i], pass)) - chanceOf(samples[i].score);
            sum += miss * miss;
        }
        sums[thread] = sum;
    });
    double total = 0;
    for (double sum : sums) total += sum;
    return total / double(std::max<std::size_t>(samples.size(), 1));
}

template <class Whole>
void write(std::ostream& out, float value, float factor) {
    constexpr float limit = std::numeric_limits<Whole>::max();
    const Whole whole = Whole(std::clamp(std::round(value * factor), -limit, limit));
    out.write(reinterpret_cast<const char*>(&whole), sizeof whole);
}

void save(const Network& net, const std::string& name) {
    std::ofstream out(name, std::ios::binary);
    for (float value : net.layers[Start]) write<std::int16_t>(out, value, 255);
    for (float value : net.layers[Features]) write<std::int16_t>(out, value, 255);
    for (int row = 0; row < hidden; ++row)
        for (int k = 0; k < 2 * width; ++k) write<std::int8_t>(out, net.layers[Dense][row * inputs + k], 64);
    auto plain = [&](float value) { out.write(reinterpret_cast<const char*>(&value), sizeof value); };
    for (int hint = 0; hint < hintCount; ++hint)
        for (int row = 0; row < hidden; ++row) plain(net.layers[Dense][row * inputs + 2 * width + hint]);
    for (Layer layer : {Bias, Outer, OuterBias})
        for (float value : net.layers[layer]) plain(value);
}

int main(int count, char** words) {
    if (count < 5) {
        std::cerr << "train OUTPUT PASSES THREADS INPUT...\n";
        return 1;
    }
    init();
    const int passes = std::stoi(words[2]), threads = std::stoi(words[3]);
    std::vector<Sample> samples, held;
    for (int i = 4; i < count; ++i) {
        std::ifstream file(words[i]);
        std::vector<Sample> batch;
        Sample sample;
        for (std::string line; std::getline(file, line);)
            if (read(line, sample)) batch.push_back(sample);
        const auto split = batch.begin() + std::ptrdiff_t(batch.size() * 11 / 12);
        samples.insert(samples.end(), batch.begin(), split);
        held.insert(held.end(), split, batch.end());
    }
    if (samples.size() < batchSize) {
        std::cerr << "too few positions\n";
        return 1;
    }

    std::mt19937_64 chance(11);
    std::uniform_real_distribution<float> spread(-1, 1);
    Network net, mean, power;
    for (float& value : net.layers[Features]) value = spread(chance) * 2 / std::sqrt(24.f * width);
    for (float& value : net.layers[Start]) value = 0.2f;
    for (float& value : net.layers[Dense]) value = spread(chance) * 0.15f;
    for (float& value : net.layers[Bias]) value = 0.3f;
    for (float& value : net.layers[Outer]) value = spread(chance) * 0.05f;
    std::vector<Network> slopes(threads);
    const long steps = long(passes) * long(samples.size() / batchSize);
    long step = 0;
    std::cout << samples.size() << " positions, " << held.size() << " held back" << std::endl;

    for (int pass = 1; pass <= passes; ++pass) {
        std::shuffle(samples.begin(), samples.end(), chance);
        for (std::size_t from = 0; from + batchSize <= samples.size(); from += batchSize) {
            together(threads, [&](int thread) {
                slopes[thread].clear();
                Pass work;
                for (std::size_t i = from + std::size_t(batchSize) * thread / threads; i < from + std::size_t(batchSize) * (thread + 1) / threads; ++i) {
                    const float guess = chanceOf(samples[i].core + forward(net, samples[i], work));
                    backward(net, samples[i], work, 2 * (guess - samples[i].target) * guess * (1 - guess) * slope / batchSize, slopes[thread]);
                }
            });
            ++step;
            const float fade = 0.02f + 0.49f * (1 + std::cos(std::numbers::pi_v<float> * float(step) / float(steps)));
            const float rate = peak * std::min(float(step) / warmup, 1.f) * fade;
            const float meanShare = 1 - std::pow(0.9f, float(step)), powerShare = 1 - std::pow(0.999f, float(step));
            together(threads, [&](int thread) {
                for (int layer = 0; layer < LayerCount; ++layer) {
                    const std::size_t size = net.layers[layer].size();
                    const float limit = layer == OuterBias ? 100 : layer == Outer ? 8 : 1.98f, fading = layer == Features || layer == Dense ? decay : 0;
                    for (std::size_t i = size * thread / threads; i < size * (thread + 1) / threads; ++i) {
                        float change = 0;
                        for (const Network& part : slopes) change += part.layers[layer][i];
                        float &average = mean.layers[layer][i], &square = power.layers[layer][i], &value = net.layers[layer][i];
                        average = 0.9f * average + 0.1f * change;
                        square = 0.999f * square + 0.001f * change * change;
                        value -= rate * (average / meanShare / (std::sqrt(square / powerShare) + 1e-10f) + fading * value);
                        value = std::clamp(value, -limit, limit);
                    }
                }
            });
        }
        std::cout << "pass " << pass << " error " << errorOf(net, held, threads) << std::endl;
        save(net, words[1]);
    }
}
