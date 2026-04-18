const express = require('express');
const net = require('net');
const app = express();

// Serve the frontend HTML page
app.get('/', (req, res) => {
    res.sendFile(__dirname + '/index.html');
});

// The magical bridge API
app.get('/stream', (req, res) => {
    const query = req.query.q;
    if (!query) return res.status(400).send("No query provided.");

    // Create a raw TCP socket to talk to your C++ server
    const tcpClient = new net.Socket();
    
    let state = 'WAITING_FOR_PROMPT';
    let headerBuffer = Buffer.alloc(0);
    let expectedFileSize = 0;

    tcpClient.connect(8080, '127.0.0.1', () => {
        console.log(`[Node] Connected to C++ server to search for: ${query}`);
    });

    tcpClient.on('data', (chunk) => {
        if (state === 'WAITING_FOR_PROMPT') {
            // We got the "Enter the query to search and download" message.
            // Send the query + newline back to C++
            tcpClient.write(query + '\n');
            state = 'WAITING_FOR_HEADER';
        } 
        else if (state === 'WAITING_FOR_HEADER') {
            // Collect chunks until we have your exact 128-byte struct
            headerBuffer = Buffer.concat([headerBuffer, chunk]);
            
            if (headerBuffer.length >= 128) {
                // We have the full struct! Parse the C++ memory layout
                const header = headerBuffer.subarray(0, 128);
                const remainder = headerBuffer.subarray(128); // In case audio data sneaked into this packet

                // 1. long long filesize (8 bytes, Little Endian on x86)
                const filesize = header.readBigInt64LE(0);
                
                if (filesize === -1n) {
                    console.log("[Node] C++ server reported file not found.");
                    res.status(404).send("File not found on media server.");
                    tcpClient.destroy();
                    return;
                }

                expectedFileSize = Number(filesize);

                // 2. Extract string data (cleaning up trailing null bytes)
                const extension = header.subarray(8, 18).toString('utf8').replace(/\0/g, '');
                const title = header.subarray(18, 128).toString('utf8').replace(/\0/g, '');

                console.log(`[Node] Streaming: ${title}${extension} (${expectedFileSize} bytes)`);

                // Tell the browser we are sending audio!
                res.writeHead(200, {
                    'Content-Type': extension.includes('mp4') ? 'video/mp4' : 'audio/ogg',
                    'Content-Length': expectedFileSize,
                    'Accept-Ranges': 'bytes'
                });

                // If any audio data was attached to the end of the 128 byte packet, send it to the browser
                if (remainder.length > 0) {
                    res.write(remainder);
                }

                state = 'STREAMING';
            }
        } 
        else if (state === 'STREAMING') {
            // This is the magic. The raw C++ media bytes are piped instantly
            // into the Express HTTP response. ZERO processing required!
            res.write(chunk);
        }
    });

    tcpClient.on('end', () => {
        console.log("[Node] C++ server finished sending.");
        res.end(); // Tell the browser the stream is done
    });

    tcpClient.on('error', (err) => {
        console.error("[Node] TCP Error:", err.message);
        res.end();
    });

    // If the user closes the browser tab, stop downloading from C++!
    req.on('close', () => {
        console.log("[Node] Browser disconnected early. Killing TCP connection.");
        tcpClient.destroy();
    });
});

app.listen(3000, () => {
    console.log("Web Frontend running on http://localhost:3000");
});