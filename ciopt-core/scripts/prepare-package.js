// Stops packaging when the compiled engine is missing: the package would build
// fine and then fail for every user. Also adds the license notices of the code
// in the engine.
const fs = require('fs');
const path = require('path');

const engine = path.join(__dirname, '..', 'engine');
if (!['ciopt', 'ciopt.exe'].some(name => fs.existsSync(path.join(engine, name)))) {
    console.error('No compiled engine in ciopt-core/engine. Run "make" there first.');
    process.exit(1);
}

const notices = 'THIRD_PARTY_NOTICES.txt';
fs.copyFileSync(path.join(__dirname, '..', '..', notices), path.join(__dirname, '..', notices));
