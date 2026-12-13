// Keep the newest usable main-branch output per platform, never other workflows.
module.exports = async function retainArtifacts({ github, context, core, attempt }) {
  const repo = context.repo;
  const branch = 'main';
  const current = (await github.rest.actions.getWorkflowRun({ ...repo, run_id: context.runId })).data;
  const trusted = run => run.workflow_id === current.workflow_id && run.head_branch === branch &&
    ['push', 'workflow_dispatch'].includes(run.event);
  if (!trusted(current)) throw new Error('Artifact cleanup is restricted to trusted main-branch runs');

  function parse(artifact, knownRunId) {
    const match = /^(mote-(?:Linux|Windows|macOS)-[A-Za-z0-9_]+)-(\d+)-(\d+)$/.exec(artifact.name);
    const metadataId = artifact.workflow_run?.id;
    if (knownRunId !== undefined && metadataId !== undefined && metadataId !== knownRunId) return null;
    if (!match || Number(match[2]) !== (knownRunId ?? metadataId)) return null;
    return { artifact, family: match[1], attempt: Number(match[3]) };
  }
  const currentOutputs = await github.paginate(github.rest.actions.listWorkflowRunArtifacts,
    { ...repo, run_id: context.runId, per_page: 100 });
  const published = new Set(currentOutputs.map(artifact => parse(artifact, context.runId)).filter(record => record &&
    record.attempt === attempt && !record.artifact.expired).map(record => record.family));
  if (!published.size) {
    core.info('No new outputs were published; previous artifacts are unchanged.');
    return;
  }

  const all = await github.paginate(github.rest.actions.listArtifactsForRepo, { ...repo, per_page: 100 });
  const runs = new Map([[context.runId, current]]);
  const groups = new Map();
  for (const artifact of all) {
    const record = parse(artifact);
    if (!record || !published.has(record.family) || artifact.expired) continue;
    const runId = artifact.workflow_run.id;
    if (!runs.has(runId)) {
      try {
        runs.set(runId, (await github.rest.actions.getWorkflowRun({ ...repo, run_id: runId })).data);
      } catch (error) {
        if (error.status === 404) { runs.set(runId, null); continue; }
        throw error;
      }
    }
    const run = runs.get(runId);
    if (!run || run.id !== runId || !trusted(run) || artifact.workflow_run.head_branch !== run.head_branch) continue;
    record.run = run;
    if (!groups.has(record.family)) groups.set(record.family, []);
    groups.get(record.family).push(record);
  }

  for (const [family, records] of groups) {
    // Run order takes precedence over upload order: a slow old run must not
    // replace or delete newer code. Attempts distinguish re-runs of one run.
    records.sort((a, b) => a.run.run_number - b.run.run_number ||
      a.attempt - b.attempt || a.artifact.id - b.artifact.id);
    const keeper = records.pop();
    core.info(`Keeping ${family}: artifact ${keeper.artifact.id} from run ${keeper.run.id}`);
    for (const record of records) {
      try {
        await github.rest.actions.deleteArtifact({ ...repo, artifact_id: record.artifact.id });
        core.info(`Deleted older artifact ${record.artifact.id}`);
      } catch (error) {
        // Another completed cleanup may have removed it after our listing.
        if (error.status !== 404) throw error;
      }
    }
  }
};
