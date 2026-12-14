import data from '../data/codelab.json'
import { Label } from '../components/Ui'

const SOURCE = 'https://github.com/0xkinno/bystander/tree/main/codelab/finish-the-job-after-a-reset'

const PULL_REQUEST = 'https://github.com/qnx/codelabs/pull/161'

export default function Codelab() {
  const total = data.steps.reduce((sum, s) => sum + (s.minutes ?? 0), 0)
  return (
    <div className="wrap section first prose">
      <Label>Codelab · about {total} minutes</Label>
      <h1 className="page">{data.title}</h1>
      <p className="lede">{data.summary}</p>
      <p><a href={SOURCE}>Source files and the Markdown of this codelab</a> · <a href={PULL_REQUEST}>Pull request to qnx/codelabs</a></p>
      <ol className="plain">{data.steps.map((s, i) => <li key={s.title}><a href={`#step-${i + 1}`}>{i + 1}. {s.title}</a></li>)}</ol>
      {data.steps.map((s, i) => (
        <section key={s.title} id={`step-${i + 1}`}>
          <h2>{i + 1}. {s.title}</h2>
          {/* Built from the repository's own Markdown by scripts/sync.mjs. */}
          <div dangerouslySetInnerHTML={{ __html: s.html }} />
        </section>
      ))}
    </div>
  )
}
