import java.util.concurrent.TimeUnit;

public class SpawnKill {
    public static void main(String[] args) throws Exception {
        long end = System.nanoTime() + Long.parseLong(args[0]) * 1_000_000_000L;
        int n = 0, zero = 0, hung = 0;
        while (System.nanoTime() < end) {
            Process p = new ProcessBuilder("sleep", "120").start();
            ProcessHandle.Info info = p.info();
            if (info.startInstant().isEmpty()) zero++;
            String s = info.toString();
            p.destroy();
            if (!p.waitFor(6, TimeUnit.SECONDS)) {
                hung++;
                System.out.println("hung after " + n + ": " + s);
                new ProcessBuilder("ps", "-l", "-o", "pid,ppid,stat,wchan,sig,sigmask,sigignore,sigcatch,command",
                    "-p", Long.toString(p.pid())).inheritIO().start().waitFor();
                System.out.println("second destroy: " + p.toHandle().destroy()
                    + " exits: " + p.waitFor(3, TimeUnit.SECONDS));
                p.destroyForcibly().waitFor(5, TimeUnit.SECONDS);
            }
            n++;
        }
        System.out.println(n + " runs, " + zero + " without a start time, " + hung + " hung");
    }
}
