// Applies re/symbols.txt to the current program: adds the low-memory vector
// block and the custom-chip/CIA register blocks if missing, then labels every
// address. Kind "code" also disassembles and creates a function.
// Usage: -preScript SymbolsImport.java re/symbols.txt
//@category Rodland

import java.nio.file.Files;
import java.nio.file.Path;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.SourceType;

public class SymbolsImport extends GhidraScript {

    private void ensureBlock(String name, long start, long size, boolean isVolatile) throws Exception {
        Memory mem = currentProgram.getMemory();
        if (mem.contains(toAddr(start))) {
            return;
        }
        MemoryBlock b = mem.createUninitializedBlock(name, toAddr(start), size, false);
        b.setVolatile(isVolatile);
        b.setWrite(true);
    }

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        Path path = Path.of(args.length > 0 ? args[0] : "re/symbols.txt");

        ensureBlock("LOWMEM", 0x0, 0x100, false);
        ensureBlock("CIAB", 0xBFD000, 0x1000, true);
        ensureBlock("CIAA", 0xBFE000, 0x1000, true);
        ensureBlock("CUSTOM", 0xDFF000, 0x200, true);

        int n = 0;
        for (String line : Files.readAllLines(path)) {
            line = line.strip();
            if (line.isEmpty() || line.startsWith("#")) {
                continue;
            }
            String[] f = line.split("\\s+");
            Address addr = toAddr(Long.parseLong(f[0], 16));
            createLabel(addr, f[1], true, SourceType.USER_DEFINED);
            if (f[2].equals("code")) {
                disassemble(addr);
                if (getFunctionAt(addr) == null) {
                    createFunction(addr, f[1]);
                }
            }
            n++;
        }
        println("SymbolsImport: applied " + n + " symbols from " + path);
    }
}
