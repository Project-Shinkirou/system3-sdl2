// One Worker instance per session. Reads stay with the Manager file grant.
export function open(module, query, host) {
  const fs = module.instance().FS
  const safe = name => name.split('/').every(p => p && p !== '.' && p !== '..' && !/[\\:\0]/.test(p))
  fs.mkdirTree('/game')
  fs.mkdirTree('/save')
  host.paths.forEach((name, id) => {
    if (!safe(name)) throw Error('Invalid game path')
    const path = '/game/' + name
    fs.mkdirTree(path.slice(0,path.lastIndexOf('/')))
    const node = fs.create(path, 0o444)
    node.usedBytes = host.files[id].size
    node.stream_ops = {...node.stream_ops, read(stream, data, offset, length, position) {
      let total = 0
      while (total < length && position + total < node.usedBytes) {
        const n = Math.min(1048576, length-total, node.usedBytes-position-total)
        const part = data.subarray(offset+total, offset+total+n)
        if (host.readAt(id, position+total, part) !== n) throw Error('Short game read')
        total += n
      }
      return total
    }}
  })
  const saved = new Map()
  for (const [path, data] of host.saves) {
    if (!/^save\/[^/]+$/.test(path) || !safe(path)) continue
    fs.writeFile('/'+path, data)
    saved.set(path,data)
  }
  function flush() {
    for (const name of fs.readdir('/save')) {
      if (!safe(name)) continue
      const path = 'save/'+name
      const data = fs.readFile('/'+path)
      const old = saved.get(path)
      if (old && old.length === data.length && data.every((v,i)=>v===old[i])) continue
      host.write(path,data.slice())
      saved.set(path,data)
    }
  }
  return module.openPortableSession(host,{audio:true,userFiles:['save/'],periodic:true,flush})
}
