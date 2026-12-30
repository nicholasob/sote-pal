// Headless only. Run on a fresh binary import, never on a shared project.
//@category N64
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.script.GhidraScript;
import ghidra.program.disassemble.Disassembler;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.SourceType;
import java.nio.file.*;
import java.util.*;

public class ExportSote extends GhidraScript {
    private String render(DecompInterface decompiler, Function fn) {
        var result = decompiler.decompileFunction(fn, 30, monitor);
        if (!result.decompileCompleted() || result.getDecompiledFunction() == null) {
            return "// Decompilation unavailable: " + result.getErrorMessage() + "\n";
        }
        return result.getDecompiledFunction().getC();
    }

    protected void run() throws Exception {
        Path root = Path.of(getScriptArgs()[0]);
        Path out = root.resolve("build/export/c");
        Files.createDirectories(out);
        var rows = Files.readAllLines(root.resolve("docs/items.tsv"));
        var fm = currentProgram.getFunctionManager();
        if (fm.getFunctionCount() != 0 || !currentProgram.getName().equals("pal.bin"))
            throw new IllegalStateException("Expected a fresh pal.bin");
        var ranges = new LinkedHashMap<String,AddressSet>();
        AddressSet code = new AddressSet();
        for (String line : rows.subList(1, rows.size())) {
            String[] fields = line.split("\t");
            Address start = toAddr(Long.decode(fields[1]));
            AddressSet body = new AddressSet(start, start.add(Long.parseLong(fields[2]) - 1));
            ranges.put(fields[0], body);
            code.add(body);
        }
        var dis = Disassembler.getDisassembler(currentProgram, monitor, null);
        dis.disassemble(code, code, true);
        List<Function> functions = new ArrayList<>();
        for (var entry : ranges.entrySet()) {
            var body = entry.getValue();
            functions.add(fm.createFunction(entry.getKey(), body.getMinAddress(), body, SourceType.USER_DEFINED));
        }
        var failures = new ArrayList<String>();
        var decompiler = new DecompInterface();
        try {
            decompiler.openProgram(currentProgram);
            for (var fn : functions) {
                monitor.checkCancelled();
                String text = render(decompiler, fn);
                Files.writeString(out.resolve(fn.getName() + ".c"), text);
                if (text.startsWith("// Decompilation unavailable")) failures.add(fn.getName());
            }
        } finally {
            decompiler.dispose();
        }
        Files.write(out.getParent().resolve("unavailable.txt"), failures);
        Collections.shuffle(functions, new Random(0x4e535750));
        var sample = new ArrayList<String>();
        var fresh = new DecompInterface();
        try {
            fresh.openProgram(currentProgram);
            for (var fn : functions) {
                if (failures.contains(fn.getName())) continue;
                String saved = Files.readString(out.resolve(fn.getName() + ".c"));
                String live = render(fresh, fn);
                if (!saved.equals(live)) throw new IllegalStateException("Export differs for " + fn.getName());
                sample.add(fn.getName());
                if (sample.size() == 40) break;
            }
        } finally {
            fresh.dispose();
        }
        Files.write(out.getParent().resolve("compared.txt"), sample);
        println("Functions " + functions.size() + ", unavailable " + failures.size() + ", compared " + sample.size());
    }
}
