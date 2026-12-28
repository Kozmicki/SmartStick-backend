const form = document.querySelector('#login-form');
const errorMessage = document.querySelector('#login-error');

form.addEventListener('submit', async (event) => {
  event.preventDefault();
  errorMessage.hidden = true;
  const button = form.querySelector('button');
  button.disabled = true;
  try {
    const data = new FormData(form);
    const response = await fetch('/api/auth/user-web-login', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json', 'X-SmartStick-Request': '1' },
      body: JSON.stringify({ email: data.get('email'), password: data.get('password') })
    });
    const result = await response.json();
    if (!response.ok) throw new Error(result.poruka || 'Prijava nije uspjela.');
    window.location.assign('/user');
  } catch (error) {
    errorMessage.textContent = error instanceof TypeError ? 'Nije moguće povezati se s poslužiteljem.' : error.message;
    errorMessage.hidden = false;
  } finally {
    button.disabled = false;
  }
});
