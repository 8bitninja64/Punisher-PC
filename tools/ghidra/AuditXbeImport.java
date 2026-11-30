// Verify direct XBE import without changing names, bytes or analysis settings.
// Arguments: private JSON output path. Symbol matches remain analysis candidates.
// @category Recompilation
import ghidra.app.script.GhidraScript;
import ghidra.program.model.symbol.SourceType;
import com.google.gson.GsonBuilder;
import java.nio.*;
import java.nio.file.*;
import java.security.MessageDigest;
import java.util.*;

public class AuditXbeImport extends GhidraScript {
    private static final String XBE_SHA = "890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3";
    @Override public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length != 1) throw new IllegalArgumentException("Expected private JSON output");
        String source = currentProgram.getExecutablePath().replaceFirst("^/([A-Za-z]:)", "$1");
        byte[] original = Files.readAllBytes(Paths.get(source));
        String sha = HexFormat.of().formatHex(MessageDigest.getInstance("SHA-256").digest(original));
        if (!sha.equals(XBE_SHA)) throw new IllegalArgumentException("Unsupported XBE");
        ByteBuffer header = ByteBuffer.wrap(original).order(ByteOrder.LITTLE_ENDIAN);
        long base = Integer.toUnsignedLong(header.getInt(0x104));
        int sections = header.getInt(0x11c);
        int table = Math.toIntExact(Integer.toUnsignedLong(header.getInt(0x120)) - base);
        List<Object> blocks = new ArrayList<>();
        boolean correct = true;
        for (int i = 0; i < sections; ++i) {
            monitor.checkCancelled();
            int at = table + i * 56;
            int flags = header.getInt(at);
            long address = Integer.toUnsignedLong(header.getInt(at + 4));
            int length = header.getInt(at + 8), rawOffset = header.getInt(at + 12);
            int rawLength = header.getInt(at + 16);
            var block = currentProgram.getMemory().getBlock(toAddr(address));
            byte[] expected = new byte[length], actual = new byte[length];
            System.arraycopy(original, rawOffset, expected, 0, Math.min(length, rawLength));
            int read = currentProgram.getMemory().getBytes(toAddr(address), actual);
            boolean bytesEqual = read == length && Arrays.equals(expected, actual);
            boolean layoutEqual = block != null && block.getStart().getOffset() == address &&
                block.getSize() == length && block.isRead() &&
                block.isWrite() == ((flags & 1) != 0) && block.isExecute() == ((flags & 4) != 0);
            correct &= bytesEqual && layoutEqual;
            blocks.add(Map.of("address", address, "bytes", length, "raw_bytes", rawLength,
                "name", block == null ? "missing" : block.getName(),
                "bytes_equal", bytesEqual, "layout_equal", layoutEqual));
        }
        List<Object> symbols = new ArrayList<>();
        var iterator = currentProgram.getSymbolTable().getAllSymbols(true);
        while (iterator.hasNext()) {
            var symbol = iterator.next();
            if (symbol.getSource() == SourceType.DEFAULT) continue;
            symbols.add(Map.of("name", symbol.getName(true), "address", symbol.getAddress().toString(),
                "source", symbol.getSource().toString(), "type", symbol.getSymbolType().toString()));
        }
        Map<String, Object> result = new LinkedHashMap<>();
        result.put("xbe_sha256", sha);
        result.put("format", currentProgram.getExecutableFormat());
        result.put("image_base", currentProgram.getImageBase().getOffset());
        result.put("entry_function", getFunctionAt(toAddr(0x1caf64)).getName());
        result.put("section_bytes_and_layout_match", correct);
        result.put("sections", blocks);
        result.put("symbols", symbols);
        result.put("function_count", currentProgram.getFunctionManager().getFunctionCount());
        Files.writeString(Paths.get(args[0]), new GsonBuilder().setPrettyPrinting().create().toJson(result) + "\n",
            StandardOpenOption.CREATE_NEW);
        println("XBE_IMPORT_AUDIT sections=" + sections + " exact=" + correct + " named_symbols=" + symbols.size());
        if (!correct) throw new IllegalStateException("Imported section mismatch");
    }
}
