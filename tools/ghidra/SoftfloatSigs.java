// Newtonica is armv6 Thumb-1: every float/double operation is a call to a libgcc VFP helper
// (___addsf3vfp ...) plus libm. Give those helpers real C signatures (softfp ABI) so the decompiler
// shows float/double values instead of raw register pairs. Run after SetSoftfp.java on an
// ARM:LE:32:v7 import (the v6 compiler spec lacks __stdcall_softfp).
//@category Newtonica
import ghidra.app.cmd.function.ApplyFunctionSignatureCmd;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.SourceType;
import java.util.*;

public class SoftfloatSigs extends GhidraScript {
    DataType F = FloatDataType.dataType, D = DoubleDataType.dataType, I = IntegerDataType.dataType,
             U = UnsignedIntegerDataType.dataType, L = LongDataType.dataType;

    Map<String, DataType[]> sigs() {
        Map<String, DataType[]> m = new HashMap<>();
        // {return, params...}
        for (String op : new String[]{"add", "sub", "mul", "div"}) {
            m.put("__" + op + "sf3vfp", new DataType[]{F, F, F});
            m.put("__" + op + "df3vfp", new DataType[]{D, D, D});
        }
        for (String op : new String[]{"eq", "ne", "lt", "le", "gt", "ge", "unord"}) {
            m.put("__" + op + "sf2vfp", new DataType[]{I, F, F});
            m.put("__" + op + "df2vfp", new DataType[]{I, D, D});
        }
        m.put("__extendsfdf2vfp", new DataType[]{D, F});
        m.put("__truncdfsf2vfp", new DataType[]{F, D});
        m.put("__fixsfsivfp", new DataType[]{I, F});
        m.put("__fixdfsivfp", new DataType[]{I, D});
        m.put("__fixunssfsivfp", new DataType[]{U, F});
        m.put("__fixunsdfsivfp", new DataType[]{U, D});
        m.put("__floatsisfvfp", new DataType[]{F, I});
        m.put("__floatsidfvfp", new DataType[]{D, I});
        for (String f : new String[]{"sinf", "cosf", "sqrtf", "roundf"}) m.put(f, new DataType[]{F, F});
        m.put("atan2f", new DataType[]{F, F, F});
        m.put("fmodf", new DataType[]{F, F, F});
        m.put("sin", new DataType[]{D, D});
        m.put("cos", new DataType[]{D, D});
        m.put("fmod", new DataType[]{D, D, D});
        m.put("random", new DataType[]{L});
        return m;
    }

    @Override
    public void run() throws Exception {
        Map<String, DataType[]> m = sigs();
        int n = 0;
        List<Function> all = new ArrayList<>();
        currentProgram.getFunctionManager().getFunctions(true).forEach(all::add);
        currentProgram.getFunctionManager().getExternalFunctions().forEach(all::add);
        for (Function f : all) {
            String nm = f.getName();
            String key = nm;
            while (key.startsWith("_") && !m.containsKey(key)) key = key.substring(1);
            DataType[] s = m.get(key);
            if (s == null) continue;
            FunctionDefinitionDataType def = new FunctionDefinitionDataType(nm);
            def.setReturnType(s[0]);
            ParameterDefinition[] ps = new ParameterDefinition[s.length - 1];
            for (int i = 1; i < s.length; i++) ps[i - 1] = new ParameterDefinitionImpl("p" + i, s[i], null);
            def.setArguments(ps);
            try { def.setCallingConvention("__stdcall_softfp"); } catch (Exception e) { }
            ApplyFunctionSignatureCmd cmd = new ApplyFunctionSignatureCmd(f.getEntryPoint(), def, SourceType.USER_DEFINED);
            if (f.isExternal()) {
                try {
                    f.setReturnType(s[0], SourceType.USER_DEFINED);
                    List<ghidra.program.model.listing.Variable> vars = new ArrayList<>();
                    for (int i = 1; i < s.length; i++) vars.add(new ghidra.program.model.listing.ParameterImpl("p" + i, s[i], currentProgram));
                    f.replaceParameters(vars, Function.FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS, true, SourceType.USER_DEFINED);
                    f.setCallingConvention("__stdcall_softfp");
                    n++;
                } catch (Exception e) { println("ext fail " + nm + ": " + e); }
            } else if (cmd.applyTo(currentProgram)) {
                n++;
            } else println("fail " + nm + ": " + cmd.getStatusMsg());
        }
        println("softfloat signatures applied: " + n);
    }
}
