#include "./synth_io.h"
#include <functional>
#include <SDL2/SDL.h>
#include <alsa/asoundlib.h>
#include <unordered_map>
#include <cstring>
/*
 * This synth does live playback for the user
 * compile example
 *  g++ -std=c++23 -g -O3 -o ./sounds_example.exe ./live_synth_alsa_test_2.cpp -lSDL2 -lasound
 *
 */
constexpr double two_pi = 6.283185307179586476925286766559;
constexpr double max_amplitude = 32760;  // "volume"

#define CREATE_VOICES(x) vector<vector<function<double(double)>>> x
#define CREATE_DEPTH_CONTROLS(x) vector<vector<double>> x
#define CREATE_MODULATOR_FRQS(x) vector<vector<double>> x
#define CREATE_MODULATOR_EXP(x) vector<vector<double>> x
#define CREATE_FRQ_MODULATORS(x) vector<vector<function<double(double)>>> x

const unordered_map<char,int> key_mapping = {
        {'q',0}, {'w',1}, {'e',2}, {'r',3}, {'t',4},
        {'y',5}, {'u',6}, {'i',7}, {'o',8}, {'p',9},
        {'a',10}, {'s',11}, {'d',12}, {'f',13}, {'g',14},
        {'h',15}, {'j',16}, {'k',17}, {'l',18},
        {'z',19}, {'x',20}, {'c',21}, {'v',22}, {'b',23},
        {'n',24}, {'m',25}
    };

auto S_op = [](double x){ // Creates a sin wave
    return sin(x);
};

auto C_op = [](double x){ // Creates a sin wave
    return cos(x);
};
auto Constant_op =[](double x){//used for frequency operations;
    return x;
};
auto softLimit = [](double x) {
    return std::tanh(x); // maps large values into [-1,1] smoothly
};

struct Operator{
    vector<vector<function<double(double)>>> voices; // Contains voices and their operators [voice][f(x)]
    vector<vector<double>> depth_controls; //depth controls in the chains.
    vector<vector<double>> frq_controls; //frq controls in the chains.
    vector<vector<double>> exp_controls; //exp controls in the chains.

    //Instructions for the voice.
    vector<vector<double>> instructions;
    int current_instruction = 0; // Current instruction
    int running_n = 0; // local time since instruction change

    //left and right mix control how loud a operator is in either ear. if -1 left, if 1 right.
    double pan=0.0;
    vector<double> sample(double hz){ // returns a tuple ( value, left_mix, right_mix )
        vector<double> return_vector;
        double accumulated_value = 0.0;
        int voice_n = 0;
        if( (double)(running_n / hz) >= instructions[current_instruction][0]){
            current_instruction++;
            running_n = 0;
        };
        double frq = instructions[current_instruction][2]; // get frequency from current instruction
        double n = (double)running_n;
        for(const auto &voice : voices){
            double voice_value = 0.0;
            double count = 0.0;
            for(const auto &oper : voice){
                double I = 0.0;
                double exp_control = 0.0;
                I = depth_controls[voice_n][(int)count];
                exp_control = exp_controls[voice_n][(int)count];
                if( depth_controls.size() - 1 - (int)count == 0){
                    frq = frq_controls[voice_n][(int)count];
                };
                voice_value += exp(exp_controls[voice_n][(int)count] * n / hz )
                                * oper( (two_pi * n * instructions[current_instruction][2] / hz) + (I * voice_value));
                count+=1.0;
            };
            voice_n +=1;
            accumulated_value += voice_value / count;
        };
        running_n++;
        return_vector.push_back(accumulated_value);
        return_vector.push_back(pan);
        return_vector.push_back(instructions[current_instruction][1]);
        /*
         * return_vector is below
         * [wave, pan, volume]
         */
        return return_vector;
    };
};
struct Live_Operator : Operator{
    vector<double> voice_infos; /* Contains running information for Live_Operator voices such as each voices currnet time
                                * and last frequency played
                                */
    vector<vector<function<double(double)>>> frequency_functions; // Change the frequencies with time addording to function
    vector<double> sample(double vol,double frq, double hz){ // returns a tuple ( wav, pan, volume )
        vector<double> return_vector;
        double accumulated_value = 0.0;
        int voice_n = 0;
        double n = running_n / hz;
        for(const auto &voice : voices){
            double voice_value = 0.0;
            double count = 0.0;
            for(const auto &oper : voice){
                double I = 0.0;
                double exp_control = 0.0;
                I = depth_controls[voice_n][(int)count];
                exp_control = exp_controls[voice_n][(int)count];
                double temp_frq = frq;
                if( depth_controls.size() - 1 - (int)count == 0){
                    temp_frq = frq_controls[voice_n][(int)count];
                    temp_frq = softLimit(frequency_functions[voice_n][(int)count](temp_frq * n * two_pi));
                };
                voice_value += softLimit(exp(exp_controls[voice_n][(int)count] * n)
                                * oper( (two_pi * n * temp_frq) + (I * voice_value)));
                count+=1.0;
            };
            voice_n +=1;
            accumulated_value += voice_value;
        };
        return_vector.push_back(accumulated_value/voice_n);
        return_vector.push_back(pan);
        return_vector.push_back(vol);
        running_n += 1;
        /*
         * return_vector is below
         *
         * [wave, pan, volume]
         *
         */

        return return_vector;
    };
};

int main(){
    SDL_Window* window=nullptr;
    if(SDL_Init(SDL_INIT_VIDEO) < 0){
        cout<<"error line 137";
    }else{

    };
    window = SDL_CreateWindow("Simple Synth",
                              0,
                              2500,
                              650,
                              480,
                              SDL_WINDOW_SHOWN);

    vector<int16_t> left_channel;
    vector<int16_t> right_channel;

    double hz = 44100;    // samples per second
    double dt = 1.0 / hz;
    double reference_pitch = 440.0; // A4 reference pitch
    //Operator voice one
    Live_Operator voice_1;
    CREATE_VOICES(my_voices) = {{S_op,C_op},{C_op, S_op,C_op}};
    CREATE_DEPTH_CONTROLS(my_depths) = { {2.0,-1.0}, {1.0 , 4.0, 2.0} };
    CREATE_MODULATOR_FRQS(my_frqs) = {{-210, -700},{440,220,1.0}};
    CREATE_MODULATOR_EXP(my_exp) = {{-2.0,-2.0},{0.0,-2.0,-3.0}};
    CREATE_FRQ_MODULATORS(my_frq_modulators) ={ {C_op,Constant_op}, {C_op , S_op, C_op }};
    voice_1.voices = my_voices;
    voice_1.depth_controls = my_depths;
    voice_1.frq_controls = my_frqs;
    voice_1.exp_controls = my_exp;
    voice_1.frequency_functions = my_frq_modulators;
    voice_1.pan = 0.0;

    vector<Live_Operator> instrument;
    for(int i = 0; i < 26;i++){//Create a copy of the operator for each key that can be pressed
        instrument.push_back(voice_1);
    };
    bool was_key_pressed[26]; // used to figure out if key has been previously pressed i.e. held
    unsigned long long n = 0; //current sample
    for(int i =0; i<26;i++){was_key_pressed[i]=false;};
    bool keep_running = true;
    snd_pcm_t *pcm_handle;
    snd_pcm_hw_params_t *hwparams;
    snd_pcm_sw_params_t *swparams;
    unsigned int sample_rate = 44100;
    unsigned int channels = 2;
    snd_pcm_uframes_t period_size = 512;
    snd_pcm_uframes_t buffer_size = period_size * 2;

    // Open PCM device
    if (snd_pcm_open(&pcm_handle, "default", SND_PCM_STREAM_PLAYBACK, 0) < 0) {
        std::cerr << "Error opening PCM device" << std::endl;
        return -1;
    }

    // Allocate hardware params
    snd_pcm_hw_params_alloca(&hwparams);
    snd_pcm_hw_params_any(pcm_handle, hwparams);

    // Set hardware parameters
    snd_pcm_hw_params_set_access(pcm_handle, hwparams, SND_PCM_ACCESS_RW_INTERLEAVED);
    snd_pcm_hw_params_set_format(pcm_handle, hwparams, SND_PCM_FORMAT_S16_LE);
    snd_pcm_hw_params_set_channels(pcm_handle, hwparams, channels);
    snd_pcm_hw_params_set_rate_near(pcm_handle, hwparams, &sample_rate, 0);
    snd_pcm_hw_params_set_period_size_near(pcm_handle, hwparams, &period_size, 0);
    snd_pcm_hw_params_set_buffer_size_near(pcm_handle, hwparams, &buffer_size);

    // Apply hardware params
    if (snd_pcm_hw_params(pcm_handle, hwparams) < 0) {
        std::cerr << "Error setting HW params" << std::endl;
        return -1;
    }

    // Query actual values
    snd_pcm_hw_params_get_rate(hwparams, &sample_rate, 0);
    snd_pcm_hw_params_get_channels(hwparams, &channels);
    snd_pcm_hw_params_get_period_size(hwparams, &period_size, 0);
    snd_pcm_hw_params_get_buffer_size(hwparams, &buffer_size);

    std::cout << "Negotiated sample rate: " << sample_rate << " Hz\n";
    std::cout << "Negotiated channels: " << channels << "\n";
    std::cout << "Negotiated period size: " << period_size << " frames\n";
    std::cout << "Negotiated buffer size: " << buffer_size << " frames\n";
    std::cout << "Expected latency: "
              << (buffer_size * 1000.0 / sample_rate) << " ms\n";

    // Software parameters
    snd_pcm_sw_params_alloca(&swparams);
    snd_pcm_sw_params_current(pcm_handle, swparams);

    // Start playback as soon as one period is available
    snd_pcm_sw_params_set_start_threshold(pcm_handle, swparams, period_size);

    // Wake up when at least one period can be written
    snd_pcm_sw_params_set_avail_min(pcm_handle, swparams, period_size);

    if (snd_pcm_sw_params(pcm_handle, swparams) < 0) {
        std::cerr << "Error setting SW params" << std::endl;
        return -1;
    }
    // Allocate buffer
    int16_t buffer[period_size * channels];
    long current_sample = 0;

    double amplitude = 0.5;   // 50% volume


    while(keep_running){
        vector<int> keys_pressed;
        vector<int> keys_released;
        SDL_Event event;
        //Track events
        while(SDL_PollEvent(&event)){
            //Handle Each event
            if(event.type == SDL_QUIT){
                keep_running=false;
                break;
            };
            if (event.type == SDL_KEYDOWN) {
                SDL_Keycode keycode = event.key.keysym.sym;
                const char* name = SDL_GetKeyName(keycode);
                if (name && std::strlen(name) == 1) { // single character keys only
                    char key_temp = std::tolower(name[0]); // normalize to lowercase
                    auto it = key_mapping.find(key_temp);
                    if (it != key_mapping.end()) {
                        keys_pressed.push_back(it->second); // push mapped index
                    };
                };
                if(keycode==SDLK_UP){
                    reference_pitch = reference_pitch * 2.0;
                    cout<<"reference pitch: "<<reference_pitch<<"\n";
                };
                if(keycode == SDLK_DOWN){
                    reference_pitch = reference_pitch / 2.0;
                    cout<<"referencepitch: "<<reference_pitch<<"\n";
                };
            };
            if (event.type == SDL_KEYUP) {
                SDL_Keycode keycode = event.key.keysym.sym;
                const char* name = SDL_GetKeyName(keycode);

                if (name && std::strlen(name) == 1) { // single character keys only
                    char key_temp = std::tolower(name[0]); // normalize to lowercase
                    auto it = key_mapping.find(key_temp);
                    if (it != key_mapping.end()) {
                        keys_released.push_back(it->second); // push mapped index
                    };
                };
            };
        };
        for(auto &temp : keys_pressed){
            //cout<<"Key pressed: "<<temp<<"\n";
            was_key_pressed[temp] = true;
        };

        for(auto &temp : keys_released){
            was_key_pressed[temp] = false;
            //cout<<"Key released: "<<temp<<"\n";
            instrument[temp].running_n = 0.0;
        };
        int n = 0;
        int frames=period_size;
        double operator_count = 0.0;
        for(int i = 0; i < frames;i++){
            vector<double> value = {0.0,0.0};
            for (int op_number = 0; op_number < 26; op_number++) {
                if (was_key_pressed[op_number]) {
                    double frq = reference_pitch * pow(2.0, (double)(op_number- 13) /12);
                    //cout<<"operator playing\n";
                    vector<double> temp_value = instrument[op_number].sample(1.0 , frq, sample_rate);
                    double theta = (M_PI / 4.0) * (temp_value[1] + 1.0);
                    double gL = sin(theta);
                    double gR = cos(theta);
                    value[0] += softLimit(temp_value[0] * gR * temp_value[2]);
                    value[1] += softLimit(temp_value[0] * gL * temp_value[2]);
                    operator_count+=1.0;
                    //cout<<"values: "<<value[0]<<" "<<value[1]<<"\n";
                };
            };
            int16_t pcml = static_cast<int16_t>(std::clamp(value[0], -1.0, 1.0) * 32767.0);
            int16_t pcmr = static_cast<int16_t>(std::clamp(value[1], -1.0, 1.0) * 32767.0);
            buffer[i*2]   = pcml; // left
            buffer[i*2+1] = pcmr; // right
        };
        int err = snd_pcm_writei(pcm_handle, buffer, frames);
        if (err == -EPIPE) {
            std::cerr << "Buffer underrun!" << std::endl;
            snd_pcm_prepare(pcm_handle); // recover
        } else if (err < 0) {
            std::cerr << "ALSA write error: " << snd_strerror(err) << std::endl;
        }
    };
    int N = n;
    snd_pcm_drain(pcm_handle);
    snd_pcm_close(pcm_handle);
    SDL_DestroyWindow(window);//Destroy SDL window
    SDL_Quit();

    return 0;
};
