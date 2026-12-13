const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');

module.exports = async function publishPreview({ github, context, core, directory, attempt }) {
  const repo = context.repo;
  const actions = github.rest.actions;
  const repos = github.rest.repos;
  const current = (await actions.getWorkflowRun({ ...repo, run_id: context.runId })).data;
  const trusted = run => run && run.workflow_id === current.workflow_id && run.head_branch === 'main' &&
    ['push', 'workflow_dispatch'].includes(run.event);
  if (!trusted(current) || current.head_sha !== context.sha)
    throw new Error('Release publication requires the exact trusted main-branch source commit');
  const marker = /<!-- mote-preview-v1 workflow=(\d+) number=(\d+) attempt=(\d+) run=(\d+) -->/;
  const key = { number: current.run_number, attempt };
  const compare = (a, b) => a.number - b.number || a.attempt - b.attempt;
  function owned(release) {
    const match = marker.exec(release.body || '');
    if (!match || !release.prerelease || Number(match[1]) !== current.workflow_id ||
        release.tag_name !== `preview-${match[2]}-${match[3]}`) return null;
    return { release, number: Number(match[2]), attempt: Number(match[3]) };
  }
  async function listOwned() {
    return (await github.paginate(repos.listReleases, { ...repo, per_page: 100 })).map(owned).filter(Boolean);
  }
  async function remove(id) {
    try { await repos.deleteRelease({ ...repo, release_id: id }); }
    catch (error) { if (error.status !== 404) throw error; }
  }
  async function prune(previews) {
    const ready = previews.filter(item => !item.release.draft).sort(compare);
    const keeper = ready.at(-1);
    if (!keeper) throw new Error('No published preview to retain');
    for (const item of previews) {
      if (item.release.id !== keeper.release.id && compare(item, keeper) <= 0) {
        await remove(item.release.id);
        core.info(`Deleted older managed preview ${item.release.tag_name}`);
      }
    }
    // Temporary Actions outputs are only a transport to Releases. Never delete
    // another workflow's outputs or staging files from a newer run/attempt.
    const runCache = new Map([[current.id, current]]);
    const artifacts = await github.paginate(actions.listArtifactsForRepo, { ...repo, per_page: 100 });
    for (const artifact of artifacts) {
      const match = /^mote-(?:Linux|Windows|macOS)-[A-Za-z0-9_]+(?:-(?:static|shared))?-(\d+)-(\d+)$/.exec(artifact.name);
      const id = artifact.workflow_run?.id;
      if (!match || Number(match[1]) !== id) continue;
      if (!runCache.has(id)) {
        try { runCache.set(id, (await actions.getWorkflowRun({ ...repo, run_id: id })).data); }
        catch (error) { if (error.status === 404) continue; throw error; }
      }
      const run = runCache.get(id);
      if (!trusted(run) || run.id !== id || artifact.workflow_run.head_branch !== run.head_branch ||
          compare({ number: run.run_number, attempt: Number(match[2]) }, key) > 0) continue;
      try { await actions.deleteArtifact({ ...repo, artifact_id: artifact.id }); }
      catch (error) { if (error.status !== 404) throw error; }
    }
    core.info(`Latest preview: ${keeper.release.html_url}`);
    return keeper.release;
  }

  let previews = await listOwned();
  const newer = previews.find(item => !item.release.draft && compare(item, key) > 0);
  const existing = previews.find(item => !item.release.draft && compare(item, key) === 0);
  if (newer || existing) return prune(previews);

  const plan = JSON.parse(fs.readFileSync(path.join(directory, 'release-plan.json'), 'utf8'));
  if (plan.commit !== context.sha || plan.assets.length !== 12) throw new Error('Invalid release plan');
  const names = new Set();
  for (const asset of plan.assets) {
    if (path.basename(asset.name) !== asset.name ||
        !/^mote-(Linux|Windows|macOS)-[A-Za-z0-9_]+-(static|shared)\.tar\.gz(?:\.sha256)?$/.test(asset.name) || names.has(asset.name))
      throw new Error('Invalid or duplicate release asset name');
    names.add(asset.name);
    const data = fs.readFileSync(path.join(directory, asset.name));
    if (data.length !== asset.bytes || crypto.createHash('sha256').update(data).digest('hex') !== asset.sha256)
      throw new Error(`Release input changed after verification: ${asset.name}`);
  }
  for (const item of previews.filter(item => item.release.draft && compare(item, key) === 0)) await remove(item.release.id);
  const tag = `preview-${key.number}-${key.attempt}`;
  try {
    const ref = (await github.rest.git.getRef({ ...repo, ref: `tags/${tag}` })).data;
    if (ref.object.type !== 'commit' || ref.object.sha !== context.sha) throw new Error('Preview tag points to unexpected source');
  } catch (error) { if (error.status !== 404) throw error; }
  const body = `<!-- mote-preview-v1 workflow=${current.workflow_id} number=${key.number} attempt=${attempt} run=${current.id} -->\n\n` +
    `Native development builds of commit \`${context.sha}\`.\n\n` +
    `Includes static and shared libraries, public headers and all three examples for Windows, macOS and Linux. ` +
    `Each archive has a SHA-256 checksum and build manifest.\n\n` +
    `[Build and test results](https://github.com/${repo.owner}/${repo.repo}/actions/runs/${current.id}) · ` +
    `[Runtime and extraction instructions](https://github.com/${repo.owner}/${repo.repo}/blob/${context.sha}/docs/artifacts.md)\n\n` +
    `These are unsigned development previews, not stable releases or installers. Older automatically managed previews are replaced after a successful publication.`;
  const draft = (await repos.createRelease({ ...repo, tag_name: tag, target_commitish: context.sha,
    name: `Mote Preview #${key.number} — static and shared`, body,
    draft: true, prerelease: true, make_latest: 'false' })).data;
  let published = false;
  try {
    for (const asset of plan.assets) {
      const data = fs.readFileSync(path.join(directory, asset.name));
      const result = (await repos.uploadReleaseAsset({ ...repo, release_id: draft.id, name: asset.name, data,
        headers: { 'content-type': asset.name.endsWith('.gz') ? 'application/gzip' : 'text/plain',
          'content-length': data.length } })).data;
      if (result.state !== 'uploaded' || result.size !== data.length) throw new Error(`Incomplete upload: ${asset.name}`);
    }
    previews = await listOwned();
    if (previews.some(item => !item.release.draft && compare(item, key) > 0)) {
      await remove(draft.id); return prune(await listOwned());
    }
    await repos.updateRelease({ ...repo, release_id: draft.id, draft: false, prerelease: true, make_latest: 'false' });
    published = true;
  } catch (error) {
    if (!published) {
      try { await remove(draft.id); } catch (cleanup) { core.warning(`Could not remove failed draft: ${cleanup.message}`); }
    }
    throw error;
  }
  return prune(await listOwned());
};
