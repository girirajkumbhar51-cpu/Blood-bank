from flask import Flask, render_template, request, redirect, url_for
from database import init_db, get_db, add_donor, add_request, get_donors, get_requests
from algorithms import build_donor_hash, match_demo_donors, shortest_path

app = Flask(__name__)
init_db()

@app.route("/")
def index():
    return render_template("index.html", donors=get_donors(), requests=get_requests())

@app.route("/donors", methods=["GET", "POST"])
def donors():
    if request.method == "POST":
        add_donor(request.form["name"], request.form["blood_group"], request.form["city"])
        return redirect(url_for("donors"))
    return render_template("donors.html", donors=get_donors())

@app.route("/requests", methods=["GET", "POST"])
def requests_page():
    if request.method == "POST":
        add_request(request.form["patient"], request.form["blood_group"], request.form["city"])
        return redirect(url_for("requests_page"))
    return render_template("requests.html", requests=get_requests())

@app.route("/matching")
def matching():
    group = request.args.get("blood_group", "O+")
    city = request.args.get("city", "Pune")
    donors = match_demo_donors(get_donors(), group, city)
    return render_template("matching.html", donors=donors, group=group, city=city)

@app.route("/route")
def route_demo():
    path, distance = shortest_path("Hospital", "BloodBank")
    return render_template("route.html", path=path, distance=distance)

if __name__ == "__main__":
    app.run(debug=True)
