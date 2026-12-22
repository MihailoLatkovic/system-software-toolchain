#ifndef _emulator_h_
#define _emulator_h_

#include <string>
#include <vector>
#include <cstdint>
#include <map>

class Emulator {
  private:
    uint32_t gpr[16];
    uint32_t csr[3];

    std::map<uint32_t, uint8_t> mem;

    uint32_t current_instruction;
    bool error = false;

    void loadHexFile(const std::string &filename);
    uint32_t read32(uint32_t addr);
    void write32(uint32_t addr, uint32_t value);

    void halt();
    void software_interrupt();
    void call();
    void jump();
    void xchg();
    void a_op();
    void l_op();
    void shift();
    void store();
    void load();
    void wrong_op_code_intterupt();

  public:
    Emulator(const std::string &filename);

    void emulate();
};
#endif