import java.io.*;
import java.net.*;

class Client {
    public Client(String addr, int port) {
        try (
            Socket s = new Socket(addr, port);
            DataInputStream in = new DataInputStream(new BufferedInputStream(s.getInputStream()))
        ) {
            byte[] queryRequest = new byte[1024];
            int bytesRead = in.read(queryRequest);
            if (bytesRead > 0) {
              String m = new String(queryRequest, 0, bytesRead, "UTF-8");
              System.out.println(m);
            }

        } catch (UnknownHostException u) {
            System.out.println("Could not find host: " + u.getMessage());
        } catch (IOException i) {
            System.out.println("Network error: " + i.getMessage());
        }
        
        System.out.println("Connection automatically closed.");
    }
}

class Main {
    public static void main(String[] args) {
        System.out.println("Hello World!");
        new Client("127.0.0.1", 8080);
    }
}