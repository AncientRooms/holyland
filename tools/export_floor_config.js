// Development-time conversion only. The generated C table has no JavaScript dependency.
const fs = require('fs');
const vm = require('vm');
const html = fs.readFileSync(__dirname + '/ancient_rooms_floor_plan.html', 'utf8');
const scripts = [...html.matchAll(/<script>([\s\S]*?)<\/script>/g)].map(m => m[1]);
const context = vm.createContext({});
for (const script of scripts.slice(0, 3)) vm.runInContext(script, context);
const configs = vm.runInContext('CONFIGURATIONS', context);
const names = Object.keys(configs).filter(n => n !== 'Finisher' && n !== 'Finisher2');
const opNames = ['invert','fill','squarify','unchip','uncorner','unspeck','unsquare','clean','horiCut','vertCut','indiagonal','enclose','seal','shave','uncrust','undiagonal'];
function mask(values) { return values.reduce((a, n) => a | (1 << n), 0); }
let out = `/* Generated from tools/ancient_rooms_floor_plan.html; run node tools/export_floor_config.js. */\n`;
out += 'static const FloorStep floor_steps[] = {\n';
const ranges = [];
for (const name of [...names, 'Finisher', 'Finisher2']) {
  const start = ranges.reduce((n, r) => n + r.length, 0);
  const steps = configs[name];
  ranges.push({name, start, length: steps.length});
  for (const step of steps) {
    if (typeof step === 'string') {
      const id = opNames.indexOf(step);
      if (id < 0) throw Error(`Unknown step ${step}`);
      out += `  {${id + 1},0,0,0,0,0},\n`;
    } else {
      out += `  {0,${mask(step.born)},${mask(step.survive)},${step.iterations},${+step.borders},${+step.inverted}},\n`;
    }
  }
}
out += '};\nstatic const FloorConfig floor_configs[] = {\n';
for (const r of ranges) out += `  {"${r.name}",${r.start},${r.length}},\n`;
out += '};\n#define FLOOR_CONFIG_COUNT (sizeof(floor_configs)/sizeof(floor_configs[0]) - 2)\n';
fs.writeFileSync(__dirname + '/../port/platform/floor_configs.inc', out);
console.log(`${names.length} configurations, ${ranges.reduce((n,r)=>n+r.length,0)} steps`);
