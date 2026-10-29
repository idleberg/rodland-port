// Writes every user-named address back to re/symbols.txt, sorted by address.
// Kind: "code" if a function starts there, "reg" inside the custom/CIA blocks,
// "vec" below $100, otherwise "data".
// Usage: -postScript SymbolsExport.java re/symbols.txt
//@category Rodland

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.SourceType;
import ghidra.program.model.symbol.Symbol;

public class SymbolsExport extends GhidraScript {

    private String kind(Address addr) {
        if (getFunctionAt(addr) != null) {
            return "code";
        }
        MemoryBlock b = getMemoryBlock(addr);
        if (b != null && b.isVolatile()) {
            return "reg";
        }
        return addr.getOffset() < 0x100 ? "vec" : "data";
    }

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        Path path = Path.of(args.length > 0 ? args[0] : "re/symbols.txt");

        List<String> out = new ArrayList<>();
        out.add("# address name kind (reg, vec, code, data). Source of truth for names;");
        out.add("# round-trips with Ghidra via `mise run import` / `mise run symbols-export`.");
        for (Symbol s : currentProgram.getSymbolTable().getPrimarySymbolIterator(currentProgram.getMemory(), true)) {
            if (s.getSource() != SourceType.USER_DEFINED || !s.isGlobal()) {
                continue;
            }
            Address a = s.getAddress();
            if (!a.isMemoryAddress()) {
                continue;
            }
            out.add(String.format("%08X %s %s", a.getOffset(), s.getName(), kind(a)));
        }
        Files.write(path, out);
        println("SymbolsExport: wrote " + (out.size() - 2) + " symbols to " + path);
    }
}
