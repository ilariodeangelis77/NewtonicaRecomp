// Ghidra headless script: decompile every named (non-thunk) function of newtonica into
// <outdir>/<Class or c>/<name>.c plus index.tsv. The binary keeps its STABS debug map, so every
// function already has its real name (ObjC "-[Class sel]" or C "_VECAdd").
//@category Newtonica
import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;

public class NewtonicaExport extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        File out = new File(args.length > 0 ? args[0] : "decomp");
        out.mkdirs();
        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        List<String> index = new ArrayList<>();
        int ok = 0, fail = 0;
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            if (f.isThunk() || f.isExternal()) continue;
            String nm = f.getName();
            String ns = f.getParentNamespace() == null ? "" : f.getParentNamespace().getName();
            String cls = "c", sel = nm;
            if (nm.matches("^[-+]\\[\\w+ .+\\]$")) {
                cls = nm.substring(2, nm.indexOf(' '));
                sel = nm.charAt(0) + nm.substring(nm.indexOf(' ') + 1, nm.length() - 1);
            } else if (!ns.isEmpty() && !ns.equals("Global")) {
                cls = ns;
            }
            cls = cls.replaceAll("[^A-Za-z0-9_+\\-]", "_");
            if (cls.length() > 60) cls = cls.substring(0, 60);
            File d = new File(out, cls);
            d.mkdirs();
            String file = sel.replace(":", "_").replaceAll("[^A-Za-z0-9_+\\-]", "_");
            if (file.length() > 100) file = file.substring(0, 100);
            DecompileResults r = di.decompileFunction(f, 120, monitor);
            String text;
            if (r != null && r.decompileCompleted()) { text = r.getDecompiledFunction().getC(); ok++; }
            else { text = "// DECOMPILATION FAILED: " + (r == null ? "null" : r.getErrorMessage()) + "\n"; fail++; }
            long size = f.getBody().getNumAddresses();
            try (Writer w = new OutputStreamWriter(new FileOutputStream(new File(d, file + ".c")), StandardCharsets.UTF_8)) {
                w.write("// " + ns + "::" + nm + "  ea=" + f.getEntryPoint() + " size=" + size + "\n");
                w.write(text);
            }
            index.add(cls + "\t" + sel + "\t" + f.getEntryPoint() + "\t" + size);
        }
        Collections.sort(index);
        try (Writer w = new OutputStreamWriter(new FileOutputStream(new File(out, "index.tsv")), StandardCharsets.UTF_8)) {
            for (String s : index) w.write(s + "\n");
        }
        println("EXPORT DONE ok=" + ok + " fail=" + fail);
    }
}
