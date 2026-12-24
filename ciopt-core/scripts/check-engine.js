// Stops packaging when the compiled engine is missing. Without this check the
// package builds fine and then fails for every user.
const fs = require('fs');
const path = require('path');

const engine = path.join(__dirname, '..', 'engine');
if (!['ciopt', 'ciopt.exe'].some(name => fs.existsSync(path.join(engine, name)))) {
    console.error('No compiled engine in ciopt-core/engine. Run "make" there first.');
    process.exit(1);
}
