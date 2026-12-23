# ZyperOS developer docs

<section class="hero">
<div>
<h1>Build for ZyperOS</h1>
<p class="lead">Change the system itself, bring ZyperOS to a new handheld, or find out how it works. Each page here answers one question, and a check holds every file, every command and every link that a page names.</p>
<div class="hero-go">
<a class="btn go" href="contributing/start-here.md">Run it on your computer</a>
<a class="btn alt" href="system/start.md">See how it works</a>
</div>
<p class="hero-note">About 15 minutes, on a Mac or Linux. You need no handheld.</p>
</div>
</section>

<section>
<h2>What do you want to do?</h2>
<p class="sub">Each path starts at a page that needs nothing before it, and ends with something that works.</p>
<ul class="paths">
<li><a href="system/parts.md"><img src="/pixel/icons/sd.png" alt="" width="40" height="40"><div><b>Understand the system</b><span>What runs on the handheld, what is on the card, and how a start goes from the power button to the home.</span></div><div class="first">Starts with<em>The parts</em></div></a></li>
<li><a href="contributing/start-here.md"><img src="/pixel/icons/laptop.png" alt="" width="40" height="40"><div><b>Change ZyperOS</b><span>Run the launcher in a window on your computer, make a change, check it, and open a pull request.</span></div><div class="first">Starts with<em>Start here</em></div></a></li>
<li><a href="porting.md"><img src="/pixel/icons/handheld.png" alt="" width="40" height="40"><div><b>Port ZyperOS to a handheld</b><span>From the name of its chip to a release with your handheld in it. This guide is one long text in the repository today.</span></div><div class="first">Starts with<em>Adding a handheld</em></div></a></li>
</ul>
</section>

<section>
<h2>Look something up</h2>
<ul class="refs">
<li><a href="reference/checks.md"><b>The checks</b><span>What each check holds, and which files it reads.</span><span class="n">Made from the checks' own files</span></a></li>
<li><a href="../CONTRIBUTING.md"><b>Contributing to ZyperOS</b><span>What a pull request needs, and the rule of the root cause.</span><span class="n">The repository's own file</span></a></li>
</ul>
</section>

<section>
<h2>How these docs are made</h2>
<div class="made">
<div><h3>Beside the code</h3><p>Each page is a text file in the ZyperOS repository. A change to the code and the change to its page are one pull request. Every page has a link to its file.</p></div>
<div><h3>Held by a check</h3><p>A page that names a file, a command or another page which does not exist fails <code>make check-docs</code>. So does a reference table that is behind the code.</p></div>
<div><h3>For people and for programs</h3><p>Every page is also plain text, at the same address with <code>.md</code> at its end.</p></div>
</div>
</section>
