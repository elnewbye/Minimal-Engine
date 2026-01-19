#include "LoadSettings.h"
#include <vector>
#include <string>
#include <fstream>


//----------------------------------------------------------------------------------
// Global Settings 
//----------------------------------------------------------------------------------

float settings[14] = {};

void Load(const char* fileName) {
    std::ifstream file(fileName);
    if (!file.is_open()) return;		// Reads a .txt for some of the worlds and players initalization variables
										
    std::string line;
    int i = 0;
    while (std::getline(file, line) && i < 14) {
        if (!line.empty()) {
            settings[i] = std::stof(line);
            i++;
        }
    }
    file.close();
}

float GetGravity(){
    return settings[0];
}
float GetMaxSpeed(){
    return settings[1];
}
float GetCrouchSpeed(){
    return settings[2];
} 
float GetJumpForce(){
    return settings[3];
}
float GetMaxAccel(){
    return settings[4];
}
float GetNormalFriction(){
    return settings[5];
}
float GetCrouchFriction(){
    return settings[6];
}
float GetRunningFriction(){
    return settings[7];
}
float GetAirDrag(){
    return settings[8];
}
float GetControl(){
    return settings[9];
}
float GetCrouchHeight() {
    return settings[10];
}

float GetStandHeight() {
    return settings[11];
}

float GetBottomHeight() {
    return settings[12];
}

float GetShotgunAmmo() {
    return settings[13];
}

