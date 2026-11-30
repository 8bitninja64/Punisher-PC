// Export bounded ABI evidence from a privately imported image.
// Arguments: seed CSV (name,hex address), private output directory.
// @category Recompilation
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.InstructionIterator;
import java.nio.file.*;
import java.nio.charset.StandardCharsets;

public class ExportAbiEvidence extends GhidraScript {
    @Override public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length != 2) throw new IllegalArgumentException("Expected seed CSV and output directory");
        Path output = Paths.get(args[1]);
        Files.createDirectories(output);
        DecompInterface decompiler = new DecompInterface();
        if (!decompiler.openProgram(currentProgram)) throw new IllegalStateException("Decompiler initialization failed");
        try {
            for (String line : Files.readAllLines(Paths.get(args[0]), StandardCharsets.UTF_8)) {
                monitor.checkCancelled();
                if (line.isBlank()) continue;
                String[] fields = line.split(",");
                if (fields.length != 2 || !fields[0].matches("[A-Za-z_][A-Za-z0-9_]*"))
                    throw new IllegalArgumentException("Invalid seed record");
                Address entry = toAddr(Long.parseUnsignedLong(fields[1].replace("0x", ""), 16));
                disassemble(entry);
                Function function = getFunctionAt(entry);
                if (function == null) function = createFunction(entry, fields[0]);
                if (function == null) { printerr("No function at " + entry); continue; }
                StringBuilder text = new StringBuilder("// Analysis evidence only: inferred parameters require caller validation.\n");
                text.append("// ").append(fields[0]).append(" @ ").append(entry).append("\n");
                DecompileResults result = decompiler.decompileFunction(function, 20, monitor);
                if (result.decompileCompleted()) text.append(result.getDecompiledFunction().getC());
                else text.append("// Decompiler incomplete: ").append(result.getErrorMessage()).append("\n");
                text.append("\n// Instructions\n");
                InstructionIterator instructions = currentProgram.getListing().getInstructions(function.getBody(), true);
                int count = 0;
                while (instructions.hasNext() && count++ < 1200) {
                    var instruction = instructions.next();
                    text.append("// ").append(instruction.getAddress()).append("  ").append(instruction).append("\n");
                }
                Files.writeString(output.resolve(fields[0] + ".txt"), text.toString(), StandardCharsets.UTF_8,
                    StandardOpenOption.CREATE_NEW);
                println("Exported " + fields[0] + " @ " + entry);
            }
        } finally { decompiler.dispose(); }
    }
}
