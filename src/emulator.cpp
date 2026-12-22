#include "emulator.hpp"
#include <fstream>
#include <sstream>
#include <iostream>
#include <cstdlib>
#include <iomanip>

Emulator::Emulator(const std::string &filename) {
    for (int i = 0; i < 16; i++) gpr[i] = 0;
    gpr[15] = 0x40000000;
    csr[0] = csr[1] = csr[2] = 0;

    loadHexFile(filename);
}

uint32_t Emulator::read32(uint32_t addr) {
    return mem[addr] | (mem[addr+1] << 8) | (mem[addr+2] << 16) | (mem[addr+3] << 24);
}

void Emulator::write32(uint32_t addr, uint32_t value) {
    
    mem[addr+0] = (uint8_t)(value & 0xFF);
    mem[addr+1] = (uint8_t)((value >> 8) & 0xFF);
    mem[addr+2] = (uint8_t)((value >> 16) & 0xFF);
    mem[addr+3] = (uint8_t)((value >> 24) & 0xFF);
}

void Emulator::halt() {
    std::cout << "-----------------------------------------------------------------\n";
    std::cout << "Emulated processor executed halt instruction\n";
    std::cout << "Emulated processor state:\n";
    for (int i = 0; i < 16; i++) {
        std::cout << "r" << std::dec << i << "=0x"
                   << std::hex << std::setfill('0') << std::setw(8) << gpr[i] << " ";
        if (i % 4 == 3) std::cout << "\n";
    }
}

void Emulator::wrong_op_code_intterupt() {
    gpr[14] -= 4;
    mem[gpr[14]+0] = (uint8_t)(csr[0] & 0xFF);
    mem[gpr[14]+1] = (uint8_t)((csr[0] >> 8) & 0xFF);
    mem[gpr[14]+2] = (uint8_t)((csr[0] >> 16) & 0xFF);
    mem[gpr[14]+3] = (uint8_t)((csr[0] >> 24) & 0xFF);

    gpr[14] -= 4;
    mem[gpr[14]+0] = (uint8_t)(gpr[15] & 0xFF);
    mem[gpr[14]+1] = (uint8_t)((gpr[15] >> 8) & 0xFF);
    mem[gpr[14]+2] = (uint8_t)((gpr[15] >> 16) & 0xFF);
    mem[gpr[14]+3] = (uint8_t)((gpr[15] >> 24) & 0xFF);

    csr[2] = 1;          // cause = 1 (nekorektna instrukcija)
    csr[0] |= 0x4;       // maskiraj sve dalje prekide (I bit)
    gpr[15] = csr[1];    // pc <= handler
    error = true;
}

void Emulator::a_op() {
    uint32_t mod  = current_instruction & 0xF;
    uint32_t regA = (current_instruction & 0xF000) >> 12;
    uint32_t regB = (current_instruction & 0xF00) >> 8;
    uint32_t regC = (current_instruction & 0xF00000) >> 20;

    uint32_t result;
    switch (mod) {
        case 0: result = gpr[regB] + gpr[regC]; break;
        case 1: result = gpr[regB] - gpr[regC]; break;
        case 2: result = gpr[regB] * gpr[regC]; break;
        case 3:
            if (gpr[regC] == 0) { wrong_op_code_intterupt(); return; }
            result = gpr[regB] / gpr[regC];
            break;
        default:
            wrong_op_code_intterupt();
            return;
    }
    if (regA != 0) gpr[regA] = result;
}

void Emulator::l_op() {
    uint32_t mod  = current_instruction & 0xF;
    uint32_t regA = (current_instruction & 0xF000) >> 12;
    uint32_t regB = (current_instruction & 0xF00) >> 8;
    uint32_t regC = (current_instruction & 0xF00000) >> 20;

    uint32_t result;
    switch (mod) {
        case 0: result = ~gpr[regB]; break;
        case 1: result = gpr[regB] & gpr[regC]; break;
        case 2: result = gpr[regB] | gpr[regC]; break;
        case 3: result = gpr[regB] ^ gpr[regC]; break;
        default:
            wrong_op_code_intterupt();
            return;
    }
    if (regA != 0) gpr[regA] = result;
}

void Emulator::shift() {
    uint32_t mod  = current_instruction & 0xF;
    uint32_t regA = (current_instruction & 0xF000) >> 12;
    uint32_t regB = (current_instruction & 0xF00) >> 8;
    uint32_t regC = (current_instruction & 0xF00000) >> 20;

    uint32_t result;
    switch (mod) {
        case 0: result = gpr[regB] << gpr[regC]; break;
        case 1: result = gpr[regB] >> gpr[regC]; break;
        default:
            wrong_op_code_intterupt();
            return;
    }
    if (regA != 0) gpr[regA] = result;
}

void Emulator::xchg() {
    uint32_t regB = (current_instruction & 0xF00) >> 8;
    uint32_t regC = (current_instruction & 0xF00000) >> 20;

    uint32_t temp = gpr[regB];
    if (regB != 0) gpr[regB] = gpr[regC];
    if (regC != 0) gpr[regC] = temp;
}

void Emulator::jump() {
    uint32_t mod  = current_instruction & 0xF;
    uint32_t regA = (current_instruction & 0xF000) >> 12;
    uint32_t regB = (current_instruction & 0xF00) >> 8;
    uint32_t regC = (current_instruction & 0xF00000) >> 20;

    int32_t d = ((current_instruction & 0xF0000) >> 8) | ((current_instruction & 0xFF000000) >> 24);
    d = (d << 20) >> 20;

    bool taken = false;
    uint32_t target = gpr[regA] + d;

    switch (mod) {
        case 0: case 8: taken = true; break;
        case 1: case 9: taken = (gpr[regB] == gpr[regC]); break;
        case 2: case 10: taken = (gpr[regB] != gpr[regC]); break;
        case 3: case 11: taken = ((int32_t)gpr[regB] > (int32_t)gpr[regC]); break;
        default:
            wrong_op_code_intterupt();
            return;
    }

    if (!taken) return;

    if (mod >= 8) {
        uint32_t addr = target;
        target = mem[addr] | (mem[addr+1]<<8) | (mem[addr+2]<<16) | (mem[addr+3]<<24);
    }

    gpr[15] = target;
}

void Emulator::store() {
    uint32_t mod  = current_instruction & 0xF;
    uint32_t regA = (current_instruction & 0xF000) >> 12;
    uint32_t regB = (current_instruction & 0xF00) >> 8;
    uint32_t regC = (current_instruction & 0xF00000) >> 20;

    int32_t d = ((current_instruction & 0xF0000) >> 8) | ((current_instruction & 0xFF000000) >> 24);
    d = (d << 20) >> 20;

    switch (mod) {
        case 0:
            write32(gpr[regA] + gpr[regB] + d, gpr[regC]);
            break;
        case 2: {
            uint32_t addr = read32(gpr[regA] + gpr[regB] + d);
            write32(addr, gpr[regC]);
            break;
        }
        case 1:
            if (regA != 0) gpr[regA] = gpr[regA] + d;
            write32(gpr[regA], gpr[regC]);
            break;
        default:
            wrong_op_code_intterupt();
            return;
    }
}

void Emulator::load() {
    uint32_t mod  = current_instruction & 0xF;
    uint32_t regA = (current_instruction & 0xF000) >> 12;
    uint32_t regB = (current_instruction & 0xF00) >> 8;
    uint32_t regC = (current_instruction & 0xF00000) >> 20;

    int32_t d = ((current_instruction & 0xF0000) >> 8) | ((current_instruction & 0xFF000000) >> 24);
    d = (d << 20) >> 20;

    switch (mod) {
        case 0:
            if (regB > 2) { wrong_op_code_intterupt(); return; }
            if (regA != 0) gpr[regA] = csr[regB];
            break;
        case 1:
            if (regA != 0) gpr[regA] = gpr[regB] + d;
            break;
        case 2:
            if (regA != 0) gpr[regA] = read32(gpr[regB] + gpr[regC] + d);
            break;
        case 3: {
            uint32_t value = read32(gpr[regB]);
            if (regB != 0) gpr[regB] = gpr[regB] + d;
            if (regA != 0) gpr[regA] = value;
            break;
        }
        case 4:
            if (regA > 2) { wrong_op_code_intterupt(); return; }
            csr[regA] = gpr[regB];
            break;
        case 5:
            if (regA > 2 || regB > 2) { wrong_op_code_intterupt(); return; }
            csr[regA] = csr[regB] | d;
            break;
        case 6:
            if (regA > 2) { wrong_op_code_intterupt(); return; }
            csr[regA] = read32(gpr[regB] + gpr[regC] + d);
            break;
        case 7: {
            if (regA > 2) { wrong_op_code_intterupt(); return; }
            uint32_t value = read32(gpr[regB]);
            if (regB != 0) gpr[regB] = gpr[regB] + d;
            csr[regA] = value;
            break;
        }
        default:
            wrong_op_code_intterupt();
            return;
    }
}

void Emulator::call() {
    uint32_t mod  = current_instruction & 0xF;
    uint32_t regA = (current_instruction & 0xF000) >> 12;
    uint32_t regB = (current_instruction & 0xF00) >> 8;

    int32_t d = ((current_instruction & 0xF0000) >> 8) | ((current_instruction & 0xFF000000) >> 24);
    d = (d << 20) >> 20;

    uint32_t target = gpr[regA] + gpr[regB] + d;

    switch (mod) {
        case 0:
            break;
        case 1:
            target = read32(target);
            break;
        default:
            wrong_op_code_intterupt();
            return;
    }

    gpr[14] -= 4;
    write32(gpr[14], gpr[15]);

    gpr[15] = target;
}

void Emulator::software_interrupt() {
    if (current_instruction != 0x10) {
        wrong_op_code_intterupt();
        return;
    }

    gpr[14] -= 4;
    write32(gpr[14], csr[0]);   // push status

    gpr[14] -= 4;
    write32(gpr[14], gpr[15]);  // push pc (povratna adresa)

    csr[2] = 4;          // cause = 4 (softverski prekid)
    csr[0] &= ~0x1u;     // status &= ~1
    gpr[15] = csr[1];    // pc <= handler
}

void Emulator::loadHexFile(const std::string &filename) {
    std::ifstream in(filename);
    if (!in.is_open()) {
        std::cerr << "Ne mogu da otvorim ulaznu datoteku '" << filename << "'\n";
        exit(1);
    }

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;

        size_t colonPos = line.find(':');
        if (colonPos == std::string::npos) continue;

        uint32_t address = (uint32_t) strtoul(line.substr(0, colonPos).c_str(), nullptr, 16);

        std::stringstream ss(line.substr(colonPos + 1));
        std::string byteStr;
        uint32_t offset = 0;
        while (ss >> byteStr) {
            mem[address + offset] = (uint8_t) strtoul(byteStr.c_str(), nullptr, 16);
            offset++;
        }
    }
}

void Emulator::emulate() {
    while (true) {
        uint32_t pc = gpr[15];
        current_instruction = mem[pc] | (mem[pc+1] << 8) | (mem[pc+2] << 16) | (mem[pc+3] << 24);
        gpr[15] += 4;
        
        if (current_instruction == 0) {
            halt();
            return;
        }

        uint32_t opCode = (current_instruction & 0xF0) >> 4;

        switch (opCode) {
            case 1:
                software_interrupt();
                break;
            case 2:
                call();
                break;
            case 3:
                jump();
                break;
            case 4:
                xchg();
                break;
            case 5:
                a_op();
                break;
            case 6:
                l_op();
                break;
            case 7:
                shift();
                break;
            case 8:
                store();
                break;
            case 9:
                load();
                break;
            default:
                wrong_op_code_intterupt();
                break;
        }
        if (error) return;
    }
}