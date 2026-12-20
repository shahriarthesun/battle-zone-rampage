// Converts WAV files to Ogg Vorbis using SFML's built-in encoder.
// Usage: bzr_wav2ogg input.wav output.ogg [more pairs...]

#include <SFML/Audio/InputSoundFile.hpp>
#include <SFML/Audio/OutputSoundFile.hpp>

#include <cstdint>
#include <iostream>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 3 || (argc - 1) % 2 != 0) {
        std::cerr << "usage: bzr_wav2ogg in.wav out.ogg [in2.wav out2.ogg ...]\n";
        return 2;
    }
    for (int i = 1; i + 1 < argc; i += 2) {
        sf::InputSoundFile in;
        if (!in.openFromFile(argv[i])) {
            std::cerr << "cannot read " << argv[i] << "\n";
            return 1;
        }
        sf::OutputSoundFile out;
        if (!out.openFromFile(argv[i + 1], in.getSampleRate(), in.getChannelCount(), in.getChannelMap())) {
            std::cerr << "cannot write " << argv[i + 1] << "\n";
            return 1;
        }
        std::vector<std::int16_t> buf(65536);
        while (const std::uint64_t n = in.read(buf.data(), buf.size())) out.write(buf.data(), n);
        std::cout << argv[i] << " -> " << argv[i + 1] << "\n";
    }
    return 0;
}
