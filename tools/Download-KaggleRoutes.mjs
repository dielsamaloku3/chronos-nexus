import {writeFile, mkdir} from 'node:fs/promises';
import {join} from 'node:path';
// Downloads the two OpenFlights datasets published on Kaggle:
//   routes.zip   -> routes.csv (flight-route-database: who flies where)
//   airports.zip -> airports-extended.csv (airport coordinates)
const directory=process.argv[2];
if(!directory) throw new Error('Usage: node tools/Download-KaggleRoutes.mjs OUTPUT_DIRECTORY');
const datasets={
    'routes.zip':'open-flights/flight-route-database',
    'airports.zip':'open-flights/airports-train-stations-and-ferry-terminals'
};
await mkdir(directory,{recursive:true});
for(const [file,dataset] of Object.entries(datasets)){
    const response=await fetch(`https://www.kaggle.com/api/v1/datasets/download/${dataset}`);
    if(!response.ok) throw new Error(`Kaggle download of ${dataset} failed: HTTP ${response.status}`);
    const bytes=Buffer.from(await response.arrayBuffer());
    if(bytes[0]!==0x50 || bytes[1]!==0x4b) throw new Error(`Kaggle did not return a ZIP archive for ${dataset}`);
    await writeFile(join(directory,file),bytes);
    console.log(`Downloaded ${bytes.length} bytes to ${join(directory,file)}`);
}
