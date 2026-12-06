// Retrouve les fonctions d'un firmware RP2040 charge a 0x10000000 (version diagnostic).
//@category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.lang.Register;
import ghidra.program.model.lang.RegisterValue;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.mem.MemoryBlock;
import java.math.BigInteger;

public class FindFunctions extends GhidraScript {

    private int failShown = 0;

    private void addBlock(String name, long start, long len, boolean exec) throws Exception {
        Address a = toAddr(start);
        if (currentProgram.getMemory().getBlock(a) != null) return;
        MemoryBlock b = currentProgram.getMemory().createUninitializedBlock(name, a, len, false);
        b.setRead(true);
        b.setWrite(true);
        b.setExecute(exec);
        println("Bloc cree : " + name);
    }

    private boolean makeFunc(long off, boolean verbose) throws Exception {
        Address a = toAddr(off);
        if (getFunctionAt(a) != null) return false;
        if (getInstructionAt(a) == null) disassemble(a);
        Instruction ins = getInstructionAt(a);
        if (ins == null) {
            if (verbose || failShown < 5) { println("  echec desassemblage a " + a); failShown++; }
            return false;
        }
        Function f = createFunction(a, null);
        if (f == null) {
            if (verbose || failShown < 5) { println("  echec createFunction a " + a + " (" + ins + ")"); failShown++; }
            return false;
        }
        return true;
    }

    @Override
    protected void run() throws Exception {
        final long BASE = 0x10000000L;
        MemoryBlock blk = currentProgram.getMemory().getBlock(toAddr(BASE));
        if (blk == null) {
            printerr("Bloc memoire a 0x10000000 introuvable : base address incorrecte ?");
            return;
        }
        long end = blk.getEnd().getOffset();
        String lang = currentProgram.getLanguageID().toString();
        println("Langage : " + lang);
        println("Bloc flash : " + blk.getStart() + " -> " + blk.getEnd());
        if (!lang.equals("ARM:LE:32:Cortex")) {
            printerr("Mauvais langage (" + lang + "). Reimporte le fichier avec ARM:LE:32:Cortex (little endian).");
            return;
        }

        // Blocs memoire RP2040 (crees seulement s'ils manquent)
        addBlock("RAM", 0x20000000L, 0x42000L, true);
        addBlock("PERIPH", 0x40000000L, 0x20000000L, false);
        addBlock("SIO", 0xD0000000L, 0x1000000L, false);

        clearListing(blk.getStart(), blk.getEnd());
        println("Listing efface.");

        Register tmode = currentProgram.getLanguage().getRegister("TMode");
        if (tmode == null) {
            printerr("Registre TMode introuvable : mauvais langage (il faut ARM:LE:32:Cortex).");
            return;
        }
        try {
            currentProgram.getProgramContext().setValue(tmode, blk.getStart(), blk.getEnd(), BigInteger.ONE);
        } catch (Exception e) {
            printerr("TMode non applique : " + e.getMessage());
            return;
        }
        RegisterValue rv = currentProgram.getProgramContext().getRegisterValue(tmode, toAddr(BASE + 0x1E2));
        println("TMode a 0x100001e2 : " + (rv == null ? "null" : rv.getUnsignedValue()));

        // Test direct du point d'entree
        Address reset = toAddr(BASE + 0x1E2);
        boolean ok = disassemble(reset);
        Instruction first = getInstructionAt(reset);
        println("disassemble(0x100001e2) = " + ok + " ; instruction = " + first);

        int fromVectors = 0;
        for (int i = 1; i < 48; i++) {
            long v = currentProgram.getMemory().getInt(toAddr(BASE + 0x100 + 4L * i)) & 0xFFFFFFFFL;
            if (v >= BASE && v <= end) {
                if (makeFunc(v & ~1L, true)) fromVectors++;
            }
        }
        println("Fonctions depuis les vecteurs : " + fromVectors);

        int fromPrologues = 0;
        for (long off = BASE + 0x1E0; off < end - 1; off += 2) {
            int h = currentProgram.getMemory().getShort(toAddr(off)) & 0xFFFF;
            if ((h & 0xFF00) == 0xB500) {
                if (makeFunc(off, false)) fromPrologues++;
            }
        }
        println("Fonctions depuis les prologues : " + fromPrologues);
        println("Total fonctions : " + currentProgram.getFunctionManager().getFunctionCount());
    }
}
