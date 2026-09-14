#include "presentation/audio.h"

#include <iostream>

namespace flappy {
    namespace 
    {
        bool load_buffer(sf::SoundBuffer& buffer, const std::string& path)
        {
            if(!buffer.loadFromFile(path))
            {
                std::cerr << "audio: failed to load " << path << "\n";
                return false;
            }
            return true;
        }

        // The designed loudness of each sound, relative to each other. Named
        // constants rather than numbers typed into load(), because set_muted
        // has to restore these exact values — a mute that came back at 100 for
        // everything would quietly undo the mix.
        constexpr float kFlapVolume  = 55.0f;
        constexpr float kScoreVolume = 80.0f;
        constexpr float kHitVolume   = 90.0f;
    }

    void Audio::set_muted(bool muted)
    {
        const float scale = muted ? 0.0f : 1.0f;

        if (flap)  flap->setVolume(kFlapVolume  * scale);
        if (score) score->setVolume(kScoreVolume * scale);
        if (hit)   hit->setVolume(kHitVolume   * scale);
    }

    bool Audio::load(const std::string& asset_dir) 
    {
        if(!load_buffer(flap_buffer, asset_dir + "/audio/flap.wav")) 
        {
            return false;
        }

        if(!load_buffer(score_buffer, asset_dir + "/audio/score.wav")) 
        {
            return false;
        }

        if(!load_buffer(hit_buffer, asset_dir + "/audio/hit.wav")) 
        {
            return false;
        }

        flap.emplace(flap_buffer);
        score.emplace(score_buffer);
        hit.emplace(hit_buffer);

        set_muted(false);   // applies the mix above

        return true;
    }
}